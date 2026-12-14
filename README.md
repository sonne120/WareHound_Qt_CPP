# WareHound

A network packet analyzer written in **C++20 and Qt 6**. It captures live traffic and decodes it. You can filter it with a small expression language, explore it in a model/view table with statistics charts, and export it.

The point of the project is to show, in one small codebase:

- the Qt practices worth knowing: model/view, implicit sharing, threads, `QUndoStack`, `QSettings`, QtTest;
- classic design patterns, in the names used by Ezust's *Introduction to Design Patterns in C++ with Qt*;
- systems programming without Qt: `epoll`, `kqueue`, `poll`, raw `AF_PACKET` sockets and a non-blocking libpcap behind one reactor.

![WareHound capturing on en0 with libpcap + kqueue: packet table, details tree and statistics panel](img/img_1.png)

---

## Architecture

```
┌──────────────────────────────── src/app  (Qt Widgets) ─────────────────────────────────┐
│                                                                                        │
│   ┌──────────────────────────────┐        ┌─────────────────────────────────────────┐  │
│   │ MainWindow            (View) │        │ StatsPanel        PacketDetailsView     │  │
│   │  QAction menus + toolbar     │        │  QtCharts:        layer tree +          │  │
│   │  QUndoStack  (filter undo)   │        │  pps, donut,      hex dump              │  │
│   │  QSettings   (workspace)     │        │  talkers, ports                         │  │
│   └──────────────┬───────────────┘        └─────────────────────────────────────────┘  │
│                  │ signals / slots                                                     │
│   ┌──────────────▼───────────────────────────────────────────────────────────────┐     │
│   │ CaptureController        Façade + MVC controller, composition root           │     │
│   │  setBackend · start · stop · applyFilter · exportPackets · statsTick (1 Hz)  │     │
│   └──────┬──────────────────────────────────┬─────────────────────────┬──────────┘     │
└──────────┼──────────────────────────────────┼─────────────────────────┼────────────────┘
           │ creates                          │ owns                    │ owns
┌──────────▼──────────── src/capture ─┐  ┌────▼──────────── src/core ───▼──────────────────┐
│ CaptureBackendFactory               │  │ PacketTableModel ──▶ PacketFilterProxy ──▶ View │
│   (Abstract Factory)                │  │   bounded ring, 200k rows, evicts oldest        │
│ ICaptureSource                      │  │ filter::Expression   AST + Visitor              │
│  ├─ ReactorCaptureSource            │  │ TrafficStats         pps / protocols / talkers  │
│  │   (Template Method)              │  │ ExporterRegistry     CSV · text · JSONL         │
│  │   ├─ RawSocketSource             │  │                       → QSaveFile               │
│  │   │   AF_PACKET + epoll  (Linux) │  │ Packet (QSharedData) · FrameParser · hexDump    │
│  │   └─ PcapReactorSource           │  └─────────────────────────────────────────────────┘
│  │       libpcap + epoll / kqueue   │
│  └─ LibsnifferSource   (Adapter)    │  ┌──────────────────── src/io ─────────────────────┐
│ PacketBatcher   50 ms → QList       │  │ io::Reactor       pure POSIX, no Qt             │
└──────────────────┬──────────────────┘  │  Strategy: EpollBackend   (Linux)               │
                   └─────── uses ───────▶│            KqueueBackend  (macOS / BSD)         │
                                         │            PollBackend    (fallback)            │
                                         └─────────────────────────────────────────────────┘
```

Libraries:

| Target              | Depends on                     | Contents                                             |
|---------------------|--------------------------------|------------------------------------------------------|
| `warehound_core`    | Qt Core, Gui                   | packet, parser, filter DSL, model/proxy, stats, export |
| `warehound_io`      | POSIX only                     | `Reactor` (epoll / kqueue / poll)                    |
| `warehound_capture` | core, io, libpcap (libsniffer) | capture sources, batcher, factory                    |
| `WareHound`         | capture, Qt Widgets, Charts    | GUI                                                  |

## Threads

```
 capture thread (std::thread)                    GUI thread (QEventLoop)
 ────────────────────────────                    ───────────────────────
 ┌─────────────────────────────┐
 │ Reactor::poll(250 ms)       │
 │  epoll_wait / kevent / poll │
 └──────────────┬──────────────┘
                │ fd readable
 ┌──────────────▼──────────────┐
 │ onReadable()                │
 │  recvmsg ×N  / pcap_dispatch│
 │  FrameParser::parse         │
 └──────────────┬──────────────┘
                │ push  (mutex, O(1))
 ┌──────────────▼──────────────┐   QTimer 50 ms   ┌─────────────────────────────────────┐
 │ PacketBatcher               │ ───────────────▶ │ packetsReady(QList<Packet>)         │
 │  bounded: drops + counts    │  queued signal   │  ├─▶ PacketTableModel::append       │
 │  when the GUI falls behind  │                  │  │     one beginInsertRows / batch  │
 └─────────────────────────────┘                  │  └─▶ TrafficStats::addBatch         │
                                                  └─────────────────────────────────────┘
 stop():  Reactor::stop() ── eventfd (Linux) / EVFILT_USER (kqueue) / self-pipe (poll)
          wakes the blocked wait ──▶ thread leaves the loop ──▶ join()
```

The rules this follows:

- **No Qt object crosses a thread unprotected.** The capture thread touches only its reactor, its socket or pcap handle, and the batcher's mutex-protected queue. Everything else runs on the GUI thread through a queued signal.
- **Batching.** At 100k packets/s, one signal per packet would freeze the GUI. One batch every 50 ms keeps the table and charts smooth.
- **Backpressure.** The batcher has a pending limit, and the excess is counted as "UI queue" drops. The model holds at most 200k rows, evicting the oldest with `beginRemoveRows`.
- **Cheap copies.** `Packet` is a `QSharedDataPointer`: a copy is an atomic ref-count bump, so the model, proxy and stats all share one buffer.

## Capture path: raw socket + epoll

```
 ┌──────────────┐  copy of every frame  ┌──────────────────────────────────────────┐
 │ NIC / driver │ ────────────────────▶ │ kernel                                   │
 └──────────────┘                       │  SO_ATTACH_FILTER: BPF from pcap_compile │
                                        │  "tcp port 443" ── non-matching dropped  │
                                        │                    here, never copied    │
                                        └────────────────────┬─────────────────────┘
                                                             │ AF_PACKET socket readable
 ┌───────────────────────────────────────────────────────────▼──────────────────────┐
 │ RawSocketSource::onReadable()                     (level-triggered epoll)        │
 │  recvmsg(MSG_DONTWAIT | MSG_TRUNC)  ×  up to 1024 per wake-up, until EAGAIN      │
 │   ├─ cmsg SCM_TIMESTAMPNS     → kernel timestamp, ns precision                   │
 │   ├─ sll_pkttype OUTGOING on loopback → skipped (lo delivers every frame twice)  │
 │   └─ deliver(frame) → FrameParser::parse → PacketBatcher                         │
 │  every 500 ms: getsockopt(PACKET_STATISTICS) → kernel drop counter               │
 └──────────────────────────────────────────────────────────────────────────────────┘
```

## Capture backends

| Backend      | Platforms    | Mechanism                                         | Privileges    |
|--------------|--------------|---------------------------------------------------|---------------|
| `rawsocket`  | Linux        | `AF_PACKET` raw socket on an **epoll** reactor    | `CAP_NET_RAW` |
| `pcap`       | Linux, macOS | non-blocking libpcap on **epoll** / **kqueue**    | BPF access    |
| `libsniffer` | Linux, macOS | adapter over [libsniffer]'s map/reduce `Pipeline` | as `pcap`     |

- **rawsocket**: the BPF filter is compiled with `pcap_compile` and attached with `SO_ATTACH_FILTER`. Timestamps come from `SO_TIMESTAMPNS`, drops from `PACKET_STATISTICS`, promiscuous mode from `PACKET_ADD_MEMBERSHIP`.
- **pcap**: immediate mode. `pcap_get_selectable_fd` is registered with the reactor, and each wake-up runs `pcap_dispatch` for up to 512 packets.
- **libsniffer**: built from a pinned commit (`WAREHOUND_WITH_LIBSNIFFER`).

[libsniffer]: https://github.com/sonne120/libsniffer

The parser handles Ethernet, 802.1Q/QinQ VLANs, Linux SLL, BSD loopback and raw IP. It decodes IPv4 (including fragments) and IPv6 (extension headers, RFC 5952 text form), plus ARP, ICMP/ICMPv6, TCP flags and UDP. DNS, mDNS and QUIC are recognised by port.

## Display filter language

```
expr    := or
or      := and  ( ("or"  | "||") and )*
and     := unary ( ("and" | "&&")? unary )*        juxtaposition = and
unary   := ("not" | "!") unary | "(" expr ")" | term
term    := field op value | "port" N | "host" A | protocol | number | text
field   := ip.src ip.dst ip.addr|ip|host  port srcport dstport  proto
           eth.src eth.dst  len  info
op      := == != contains > >= < <=
```

```
tcp and port 443          dns or arp            not icmp
ip.src == 10.0.0.1        len > 1000            (tcp or dns) and not port 53
info contains "who has"   192.168.1             443        ← a bare number is a port
```

```
 keystroke ──▶ filter::parse() ──┬─ error ──▶ red border + "⚠ message" (at char N)
                                 └─ ok ────▶ "✓ valid" ──▶ 250 ms debounce
                                                              │
                          QUndoStack::push(SetFilterCommand) ◀┘
                                     │
                                     ▼
                     PacketFilterProxy::setExpression ──▶ invalidateFilter
```

The filter is parsed on every keystroke. An error turns the field red and shows its position. A valid filter is applied after a 250 ms debounce and pushed on the undo stack.

## Build

```bash
# Ubuntu 24.04
sudo apt install ninja-build qt6-base-dev qt6-charts-dev libpcap-dev libgl1-mesa-dev
cmake --preset debug && cmake --build --preset debug && ctest --preset debug

# macOS (Homebrew)
brew install qt ninja libpcap
cmake --preset macos && cmake --build --preset macos && ctest --preset macos
```

| Option                         | Default | Meaning                                                      |
|--------------------------------|---------|--------------------------------------------------------------|
| `WAREHOUND_WITH_LIBSNIFFER`    | ON      | fetch libsniffer (pinned) and build the `libsniffer` backend |
| `WAREHOUND_BUILD_TESTS`        | ON      | QtTest suites                                                |
| `WAREHOUND_ENABLE_SANITIZERS`  | OFF     | ASan + UBSan (`--preset asan`)                               |
| `WAREHOUND_WITH_LIBKQUEUE`     | OFF     | Linux: also build/test the kqueue backend through libkqueue  |

## Run

```bash
./WareHound                                                   # GUI, last workspace restored
sudo ./WareHound --backend pcap --interface en0 --start       # macOS
sudo ./WareHound --backend rawsocket --interface eth0 --start # Linux

# Linux, without sudo:
sudo setcap cap_net_raw,cap_net_admin+eip ./WareHound
# macOS: pcap needs read access to /dev/bpf* (e.g. Wireshark's ChmodBPF), or run with sudo
```

## Layout

```
cmake/          warnings + dependencies (libpcap, pinned libsniffer)
src/core/       Qt Core/Gui only: packet, parser, filter, model, stats, export
src/io/         POSIX reactor (epoll / kqueue / poll)
src/capture/    capture sources and factory
src/app/        Qt Widgets GUI
tests/          QtTest suites
```
