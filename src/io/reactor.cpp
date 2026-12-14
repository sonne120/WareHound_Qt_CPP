// SPDX-License-Identifier: MIT
#include "reactor.h"

#include <atomic>
#include <mutex>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <stdexcept>
#include <system_error>
#include <unistd.h>
#include <unordered_map>

#if defined(__linux__)
#  include <sys/epoll.h>
#  include <sys/eventfd.h>
#  define WH_HAVE_EPOLL 1
#endif
// WH_USE_LIBKQUEUE: Linux build against libkqueue, so CI exercises the kqueue backend too.
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(WH_USE_LIBKQUEUE)
#  include <sys/event.h>
#  include <sys/time.h>
#  define WH_HAVE_KQUEUE 1
#endif

namespace wh::io {

void Fd::reset(int fd) noexcept
{
    if (m_fd >= 0) ::close(m_fd);
    m_fd = fd;
}

namespace {

[[noreturn]] void throwErrno(const char *what)
{
    throw std::system_error(errno, std::generic_category(), what);
}

void setNonBlockingCloexec(int fd)
{
    const int fl = ::fcntl(fd, F_GETFL, 0);
    ::fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
}

struct Ready { int fd; std::uint32_t events; };

} // namespace

// ---- Strategy interface --------------------------------------------------
class ReactorBackend
{
public:
    virtual ~ReactorBackend() = default;
    virtual const char *name() const = 0;
    virtual void add(int fd, std::uint32_t interest) = 0;
    virtual void modify(int fd, std::uint32_t interest) = 0;
    virtual void remove(int fd) = 0;
    // Fills `out` with ready fds; returns false if woken via wake().
    virtual void wait(int timeoutMs, std::vector<Ready> &out) = 0;
    virtual void wake() = 0;
};

#if WH_HAVE_EPOLL
class EpollBackend final : public ReactorBackend
{
public:
    EpollBackend() : m_ep(::epoll_create1(EPOLL_CLOEXEC)), m_wake(::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC))
    {
        if (!m_ep.valid()) throwErrno("epoll_create1");
        if (!m_wake.valid()) throwErrno("eventfd");
        epoll_event e{};
        e.events = EPOLLIN;
        e.data.fd = m_wake.get();
        if (::epoll_ctl(m_ep.get(), EPOLL_CTL_ADD, m_wake.get(), &e) < 0) throwErrno("epoll_ctl(wake)");
    }
    const char *name() const override { return "epoll"; }

    void add(int fd, std::uint32_t i) override    { ctl(EPOLL_CTL_ADD, fd, i); }
    void modify(int fd, std::uint32_t i) override { ctl(EPOLL_CTL_MOD, fd, i); }
    void remove(int fd) override { ::epoll_ctl(m_ep.get(), EPOLL_CTL_DEL, fd, nullptr); }

    void wait(int timeoutMs, std::vector<Ready> &out) override
    {
        epoll_event evs[64];
        const int n = ::epoll_wait(m_ep.get(), evs, 64, timeoutMs);
        if (n < 0) { if (errno == EINTR) return; throwErrno("epoll_wait"); }
        for (int i = 0; i < n; ++i) {
            if (evs[i].data.fd == m_wake.get()) {
                std::uint64_t v;
                while (::read(m_wake.get(), &v, sizeof v) > 0) {}
                continue;
            }
            std::uint32_t ev = 0;
            if (evs[i].events & EPOLLIN)                ev |= Event::Readable;
            if (evs[i].events & EPOLLOUT)               ev |= Event::Writable;
            if (evs[i].events & EPOLLERR)               ev |= Event::Error;
            if (evs[i].events & (EPOLLHUP | EPOLLRDHUP)) ev |= Event::Hangup;
            out.push_back({evs[i].data.fd, ev});
        }
    }

    void wake() override
    {
        const std::uint64_t one = 1;
        [[maybe_unused]] auto r = ::write(m_wake.get(), &one, sizeof one);
    }

private:
    // Level-triggered on purpose: a handler may read only part of the data
    // (pcap_dispatch reads at most N packets) and will be called again.
    void ctl(int op, int fd, std::uint32_t interest)
    {
        epoll_event e{};
        e.events  = EPOLLRDHUP;
        if (interest & Event::Readable) e.events |= EPOLLIN;
        if (interest & Event::Writable) e.events |= EPOLLOUT;
        e.data.fd = fd;
        if (::epoll_ctl(m_ep.get(), op, fd, &e) < 0) throwErrno("epoll_ctl");
    }

    Fd m_ep;
    Fd m_wake;
};
#endif

#if WH_HAVE_KQUEUE
class KqueueBackend final : public ReactorBackend
{
public:
    KqueueBackend() : m_kq(::kqueue())
    {
        if (!m_kq.valid()) throwErrno("kqueue");
        ::fcntl(m_kq.get(), F_SETFD, FD_CLOEXEC);
        struct kevent ev;
        EV_SET(&ev, kWakeIdent, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, nullptr);
        if (::kevent(m_kq.get(), &ev, 1, nullptr, 0, nullptr) < 0) throwErrno("kevent(EVFILT_USER)");
    }
    const char *name() const override { return "kqueue"; }

    void add(int fd, std::uint32_t i) override    { apply(fd, i, 0); m_interest[fd] = i; }
    void modify(int fd, std::uint32_t i) override { apply(fd, i, m_interest[fd]); m_interest[fd] = i; }
    void remove(int fd) override
    {
        apply(fd, 0, m_interest[fd]);
        m_interest.erase(fd);
    }

    void wait(int timeoutMs, std::vector<Ready> &out) override
    {
        struct kevent evs[64];
        timespec ts{timeoutMs / 1000, long(timeoutMs % 1000) * 1000000L};
        const int n = ::kevent(m_kq.get(), nullptr, 0, evs, 64, timeoutMs < 0 ? nullptr : &ts);
        if (n < 0) { if (errno == EINTR) return; throwErrno("kevent"); }
        for (int i = 0; i < n; ++i) {
            if (evs[i].filter == EVFILT_USER) continue;            // wake-up
            std::uint32_t ev = 0;
            if (evs[i].filter == EVFILT_READ)  ev |= Event::Readable;
            if (evs[i].filter == EVFILT_WRITE) ev |= Event::Writable;
            if (evs[i].flags & EV_EOF)         ev |= Event::Hangup;
            if (evs[i].flags & EV_ERROR)       ev |= Event::Error;
            out.push_back({int(evs[i].ident), ev});
        }
    }

    void wake() override
    {
        struct kevent ev;
        EV_SET(&ev, kWakeIdent, EVFILT_USER, 0, NOTE_TRIGGER, 0, nullptr);
        ::kevent(m_kq.get(), &ev, 1, nullptr, 0, nullptr);
    }

private:
    static constexpr uintptr_t kWakeIdent = 0x5748;  // 'WH'

    void apply(int fd, std::uint32_t want, std::uint32_t had)
    {
        struct kevent ch[2];
        int n = 0;
        auto change = [&](std::uint32_t bit, short filter) {
            if ((want & bit) && !(had & bit)) EV_SET(&ch[n++], fd, filter, EV_ADD, 0, 0, nullptr);
            if (!(want & bit) && (had & bit)) EV_SET(&ch[n++], fd, filter, EV_DELETE, 0, 0, nullptr);
        };
        change(Event::Readable, EVFILT_READ);
        change(Event::Writable, EVFILT_WRITE);
        if (n && ::kevent(m_kq.get(), ch, n, nullptr, 0, nullptr) < 0 && errno != ENOENT && errno != EBADF)
            throwErrno("kevent(change)");
    }

    Fd m_kq;
    std::unordered_map<int, std::uint32_t> m_interest;
};
#endif

class PollBackend final : public ReactorBackend
{
public:
    PollBackend()
    {
        int p[2];
        if (::pipe(p) < 0) throwErrno("pipe");
        m_wakeRead.reset(p[0]);
        m_wakeWrite.reset(p[1]);
        setNonBlockingCloexec(p[0]);
        setNonBlockingCloexec(p[1]);
    }
    const char *name() const override { return "poll"; }

    void add(int fd, std::uint32_t i) override    { m_interest[fd] = i; }
    void modify(int fd, std::uint32_t i) override { m_interest[fd] = i; }
    void remove(int fd) override                  { m_interest.erase(fd); }

    void wait(int timeoutMs, std::vector<Ready> &out) override
    {
        m_pfds.clear();
        m_pfds.push_back({m_wakeRead.get(), POLLIN, 0});
        for (const auto &[fd, i] : m_interest) {
            short ev = 0;
            if (i & Event::Readable) ev |= POLLIN;
            if (i & Event::Writable) ev |= POLLOUT;
            m_pfds.push_back({fd, ev, 0});
        }
        const int n = ::poll(m_pfds.data(), nfds_t(m_pfds.size()), timeoutMs);
        if (n < 0) { if (errno == EINTR) return; throwErrno("poll"); }
        if (m_pfds[0].revents) {
            char buf[64];
            while (::read(m_wakeRead.get(), buf, sizeof buf) > 0) {}
        }
        for (std::size_t k = 1; k < m_pfds.size(); ++k) {
            const short r = m_pfds[k].revents;
            if (!r) continue;
            std::uint32_t ev = 0;
            if (r & POLLIN)  ev |= Event::Readable;
            if (r & POLLOUT) ev |= Event::Writable;
            if (r & (POLLERR | POLLNVAL)) ev |= Event::Error;
            if (r & POLLHUP) ev |= Event::Hangup;
            out.push_back({m_pfds[k].fd, ev});
        }
    }

    void wake() override
    {
        const char c = 1;
        [[maybe_unused]] auto r = ::write(m_wakeWrite.get(), &c, 1);
    }

private:
    Fd m_wakeRead, m_wakeWrite;
    std::unordered_map<int, std::uint32_t> m_interest;
    std::vector<pollfd> m_pfds;
};

// ---- Reactor --------------------------------------------------------------
struct Reactor::Impl
{
    std::unique_ptr<ReactorBackend> backend;
    // shared_ptr so a handler survives being removed while it runs.
    std::unordered_map<int, std::shared_ptr<Handler>> handlers;
    std::vector<Ready> ready;
    std::atomic<bool> stop{false};
    std::mutex tasksMutex;
    std::vector<std::function<void()>> tasks;
};

Reactor::Reactor(Backend b) : d(std::make_unique<Impl>())
{
    if (b == Backend::Auto) b = availableBackends().front();
    switch (b) {
#if WH_HAVE_EPOLL
    case Backend::Epoll:  d->backend = std::make_unique<EpollBackend>(); break;
#endif
#if WH_HAVE_KQUEUE
    case Backend::Kqueue: d->backend = std::make_unique<KqueueBackend>(); break;
#endif
    case Backend::Poll:   d->backend = std::make_unique<PollBackend>(); break;
    default: throw std::invalid_argument(std::string("reactor backend not available: ") + name(b));
    }
}

Reactor::~Reactor() = default;

void Reactor::add(int fd, std::uint32_t interest, Handler h)
{
    if (d->handlers.count(fd)) throw std::logic_error("fd already registered");
    d->backend->add(fd, interest);
    d->handlers.emplace(fd, std::make_shared<Handler>(std::move(h)));
}

void Reactor::modify(int fd, std::uint32_t interest) { d->backend->modify(fd, interest); }

void Reactor::remove(int fd)
{
    if (d->handlers.erase(fd)) d->backend->remove(fd);
}

bool Reactor::contains(int fd) const { return d->handlers.count(fd) != 0; }
std::size_t Reactor::size() const { return d->handlers.size(); }

int Reactor::poll(std::chrono::milliseconds timeout)
{
    d->ready.clear();
    d->backend->wait(int(timeout.count()), d->ready);
    int called = 0;
    for (const Ready &r : d->ready) {
        auto it = d->handlers.find(r.fd);
        if (it == d->handlers.end()) continue;      // removed by an earlier handler this round
        const std::shared_ptr<Handler> h = it->second;
        (*h)(r.events);
        ++called;
    }
    std::vector<std::function<void()>> tasks;
    {
        std::lock_guard lock(d->tasksMutex);
        tasks.swap(d->tasks);
    }
    for (auto &t : tasks) { t(); ++called; }
    return called;
}

void Reactor::post(std::function<void()> task)
{
    {
        std::lock_guard lock(d->tasksMutex);
        d->tasks.push_back(std::move(task));
    }
    d->backend->wake();
}

void Reactor::run()
{
    while (!d->stop.load(std::memory_order_acquire)) poll(std::chrono::milliseconds(-1));
}

void Reactor::stop()
{
    d->stop.store(true, std::memory_order_release);
    d->backend->wake();
}

bool Reactor::stopRequested() const { return d->stop.load(std::memory_order_acquire); }
void Reactor::resetStop() { d->stop.store(false, std::memory_order_release); }

const char *Reactor::backendName() const { return d->backend->name(); }

std::vector<Reactor::Backend> Reactor::availableBackends()
{
    std::vector<Backend> out;
#if WH_HAVE_EPOLL
    out.push_back(Backend::Epoll);
#endif
#if WH_HAVE_KQUEUE
    out.push_back(Backend::Kqueue);
#endif
    out.push_back(Backend::Poll);
    return out;
}

const char *Reactor::name(Backend b)
{
    switch (b) {
    case Backend::Auto:   return "auto";
    case Backend::Epoll:  return "epoll";
    case Backend::Kqueue: return "kqueue";
    case Backend::Poll:   return "poll";
    }
    return "?";
}

} // namespace wh::io
