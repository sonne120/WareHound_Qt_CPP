// SPDX-License-Identifier: MIT
// Single-threaded I/O reactor in pure C++ (no Qt).
//
//   Linux  : epoll  (level-triggered)  + eventfd wake-up
//   macOS  : kqueue                    + EVFILT_USER wake-up
//   other  : poll()                    + self-pipe wake-up
//
// The backend is a Strategy chosen at construction; tests run the same
// suite against every backend available on the build host.
#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace wh::io {

// RAII file descriptor: close() exactly once, move-only.
class Fd
{
public:
    Fd() = default;
    explicit Fd(int fd) noexcept : m_fd(fd) {}
    Fd(Fd &&o) noexcept : m_fd(o.release()) {}
    Fd &operator=(Fd &&o) noexcept { if (this != &o) { reset(o.release()); } return *this; }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    ~Fd() { reset(); }

    int  get() const noexcept { return m_fd; }
    bool valid() const noexcept { return m_fd >= 0; }
    int  release() noexcept { const int f = m_fd; m_fd = -1; return f; }
    void reset(int fd = -1) noexcept;

private:
    int m_fd = -1;
};

namespace Event {
inline constexpr std::uint32_t Readable = 1u << 0;
inline constexpr std::uint32_t Writable = 1u << 1;
inline constexpr std::uint32_t Error    = 1u << 2;
inline constexpr std::uint32_t Hangup   = 1u << 3;
} // namespace Event

class ReactorBackend;   // Strategy

class Reactor
{
public:
    enum class Backend { Auto, Epoll, Kqueue, Poll };
    using Handler = std::function<void(std::uint32_t events)>;

    explicit Reactor(Backend backend = Backend::Auto);
    ~Reactor();
    Reactor(const Reactor &) = delete;
    Reactor &operator=(const Reactor &) = delete;

    // Registration: call from the reactor thread (or before run()).
    void add(int fd, std::uint32_t interest, Handler handler);
    void modify(int fd, std::uint32_t interest);
    void remove(int fd);
    bool contains(int fd) const;
    std::size_t size() const;

    // Waits up to `timeout` (negative = forever), dispatches ready handlers.
    // Returns the number of handlers called. A handler may add/remove fds,
    // including its own.
    int poll(std::chrono::milliseconds timeout);

    // Thread-safe: queue a task to run on the reactor thread (wakes poll()).
    void post(std::function<void()> task);

    void run();          // poll() until stop()
    void stop();         // thread-safe; wakes a blocked poll()
    bool stopRequested() const;
    void resetStop();

    const char *backendName() const;
    static std::vector<Backend> availableBackends();
    static const char *name(Backend b);

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace wh::io
