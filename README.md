# WareHound

A network packet analyzer written in **C++20 and Qt 6**. It captures live traffic and decodes it. You can filter it with a small expression language, explore it in a model/view table with statistics charts, export it, and **stream it to other programs over TCP**. The stream can be protected by a JWT.

The point of the project is to show, in one small codebase:

- the Qt practices worth knowing: model/view, implicit sharing, threads, `QUndoStack`, `QSettings`, QtTest;
- classic design patterns, in the names used by Ezust's *Introduction to Design Patterns in C++ with Qt*;
- systems networking without Qt: `epoll`, `kqueue`, `poll`, raw `AF_PACKET` sockets, a non-blocking libpcap, and a TCP server driven by a reactor.

```
┌────────────────────────────────────────────────────────────────────────┐
│ Backend [Raw socket ▾]  Interface [eth0 ▾]  [tcp port 443   ] ▶ ■ ⌫    │
├────────────────────────────────────────────────────────────────────────┤
│ Filter [ (tcp or dns) and not port 22                    ] ✓ valid     │
├───────────────────────────────────────────────────┬────────────────────┤
│ No.  Time         Source      Destination  Proto  │ Capture summary    │
│ 3134 16:37:09.289 192.168.1.42 151.101.1.69 TCP   │ Packets/s  ▁▂▅▇▇   │
│ 3135 16:37:09.289 192.168.1.77 192.168.1.10 ARP   │ Protocols  ◔ donut │
│ ...                                               │ Top talkers ▬▬▬    │
├───────────────────────────────────────────────────┤ Top ports  table   │
│ Details │ Hex dump   (layer tree / offset view)   │                    │
└───────────────────────────────────────────────────┴────────────────────┘
 Captured: 3152   Shown: 3152 / 3152   Dropped: 0   Raw socket   Stream :9555
```

---

## Architecture

```
                    ┌──────────────────────── src/app (Qt Widgets) ─────────────────────────┐
                    │  MainWindow ── QAction/menus/toolbar, QUndoStack, QSettings memento   │
                    │      │  (View)                                                        │
                    │      ▼                                                                │
                    │  CaptureController  ── Façade / MVC controller, composition root      │
                    │   │        │          │                 │                             │
                    └───┼────────┼──────────┼─────────────────┼─────────────────────────────┘
                        │        │          │                 │
   src/capture          ▼        │          │                 ▼               src/core/net, src/io
 ┌──────────────────────────┐    │          │      ┌──────────────────────────────────┐
 │ CaptureBackendFactory    │    │          │      │ IStreamPublisher (interface)     │
 │  (Abstract Factory)      │    │          │      │   ├─ StreamServer   (QTcpServer, │
 │ ICaptureSource           │    │          │      │   │   acceptor + N IoWorker      │
 │  ├─ ReactorCaptureSource │    │          │      │   │   QThreads)                  │
 │  │  (Template Method)    │    │          │      │   └─ ReactorStreamServer         │
 │  │  ├─ RawSocketSource   │    │          │      │       (POSIX sockets on Reactor) │
 │  │  │   AF_PACKET + epoll│    │          │      │ FrameCodec · JWT HS256 Verifier  │
 │  │  └─ PcapReactorSource │    │          │      └──────────────────────────────────┘
 │  ├─ LibsnifferSource     │    │          │
 │  │   (Adapter)           │    │          │
 │  └─ SyntheticSource      │    │          │
 │ PacketBatcher (50 ms)    │    │          │
 └────────────┬─────────────┘    │          │
              │ QList<Packet>    ▼          ▼                                      src/core
 ┌────────────┴───────────────────────────────────────────────────────────────────────────┐
 │ Packet (QSharedData)   FrameParser   filter::Expression (AST + Visitor)   TrafficStats │
 │ PacketTableModel (bounded ring)  ──▶  PacketFilterProxy  ──▶  QTableView               │
 │ ExporterRegistry (Factory Method): CSV · text · JSON Lines   →  QSaveFile              │
 └────────────────────────────────────────────────────────────────────────────────────────┘

 src/io:  Reactor ── Strategy: EpollBackend (Linux) │ KqueueBackend (macOS/BSD) │ PollBackend
```

Libraries:

| Target              | Depends on                     | Contents                                                      |
|---------------------|--------------------------------|---------------------------------------------------------------|
| `warehound_core`    | Qt Core, Gui, Network          | packet, parser, filter DSL, model/proxy, stats, export, stream server, JWT |
| `warehound_io`      | core, POSIX only               | `Reactor` (epoll/kqueue/poll), `ReactorStreamServer`          |
| `warehound_capture` | core, io, libpcap (libsniffer) | capture sources, batcher, factory                             |
| `WareHound`         | capture, Qt Widgets, Charts    | GUI                                                           |
| `wh-stream-client`  | `frame_codec.h` only           | Qt-free stream consumer                                       |

## Threads

```
 capture thread (std::thread)          GUI thread (QEventLoop)                 stream I/O
 ────────────────────────────          ───────────────────────                 ──────────
 Reactor::poll(250 ms)                                                         Qt impl:
   epoll_wait / kevent / poll                                                   acceptor (GUI)
   └─ onReadable()                                                              → IoWorker #1..N
      recvmsg / pcap_dispatch                                                     QThread each
      FrameParser::parse ──┐                                                      (round-robin)
                           │ push (mutex, O(1))
                           ▼
                  PacketBatcher ── QTimer 50 ms ──▶ packetsReady(QList<Packet>)
                  (bounded: drops +                   │
                   counts when full)                  ├─▶ PacketTableModel::append  (one
                                                      │     beginInsertRows per batch)
                                                      ├─▶ TrafficStats::addBatch
                                                      └─▶ IStreamPublisher::publish ──▶ encode
                                                            once, share the frame       Reactor impl:
                                                                                         1 thread,
 stop(): Reactor::stop() → eventfd / EVFILT_USER / self-pipe wakes the wait, join()      epoll_wait
```

The rules this follows:

- **No Qt object crosses a thread unprotected.** The capture thread only touches the reactor, its socket and the batcher's mutex-protected queue. Everything else happens on the GUI thread through a queued signal.
- **Batching.** At 100k packets/s, one signal per packet would freeze the GUI. One signal per 50 ms batch keeps the table and charts smooth.
- **Backpressure everywhere.** The batcher has a pending limit. The model holds at most 200k rows (`beginRemoveRows` evicts the oldest). Each stream client has a soft limit (frames are dropped and counted) and a hard limit (the client is disconnected).
- `Packet` is a `QSharedDataPointer`: copies are atomic ref-count bumps, and the model, proxy, stats and stream all share one buffer.

## Design patterns

| Pattern (Ezust)        | Where                                                   | Why                                                    |
|------------------------|---------------------------------------------------------|--------------------------------------------------------|
| Flyweight / implicit sharing | `Packet` (`QSharedData`)                          | cheap copies between threads and models                |
| MVC / Model-View       | `PacketTableModel` + `PacketFilterProxy` + `QTableView` | lazy rows, sorting, filtering without copies           |
| Façade / controller    | `CaptureController`                                     | the window never sees sockets, threads or factories    |
| Abstract Factory       | `CaptureBackendFactory` → `ICaptureSource`              | backends chosen at runtime, `#if` kept in one file     |
| Template Method        | `ReactorCaptureSource::start/stop` (final) → hooks      | the thread/reactor/stats skeleton is written once      |
| Strategy               | `Reactor` backends epoll / kqueue / poll                | same API, chosen per OS (or forced in tests)           |
| Adapter                | `LibsnifferSource` over `sniff::Pipeline`               | a third-party callback API behind our interface        |
| Interpreter + Composite + Visitor | `filter::Node` = `variant<Match,Text,Not,And,Or>` | the DSL is an AST; eval and print are `std::visit`s |
| Command                | `SetFilterCommand` on `QUndoStack` (`mergeWith`)        | Ctrl+Z on display filters, typing merges               |
| Memento                | `MainWindow::saveWorkspace/restoreWorkspace` (`QSettings`, versioned) | window, splitter, columns, backend, filter |
| Factory Method + Registry | `ExporterRegistry` (`Q_GLOBAL_STATIC`)              | new formats register themselves; dialog filter is generated |
| Observer               | signals/slots across the whole app                      | sources, model, stats and stream are decoupled         |
| Dependency Inversion   | `IStreamPublisher` (two implementations)                | the controller does not care how bytes reach sockets   |
| RAII                   | `io::Fd`, `pcap_t` deleter, `QSaveFile`                 | no leaked descriptors on any error path                |

## Capture backends

| id           | Platforms  | How it works                                                                                                    | Privileges |
|--------------|------------|-----------------------------------------------------------------------------------------------------------------|------------|
| `rawsocket`  | Linux      | `socket(AF_PACKET, SOCK_RAW)` in a level-triggered **epoll** reactor. The BPF filter is compiled with `pcap_compile` and attached with `SO_ATTACH_FILTER`. Timestamps come from `SO_TIMESTAMPNS` cmsg, drops from `PACKET_STATISTICS`, promiscuous mode from `PACKET_ADD_MEMBERSHIP` | `CAP_NET_RAW` |
| `pcap`       | Linux, macOS | libpcap in **non-blocking immediate mode**. `pcap_get_selectable_fd` goes into the reactor (epoll or **kqueue**) and each wake-up runs `pcap_dispatch` for up to 512 packets | BPF access |
| `libsniffer` | Linux, macOS | adapter over [libsniffer](https://github.com/sonne120/libsniffer)'s map/reduce `Pipeline` (pinned commit)      | as pcap |
| `synthetic`  | all        | generates realistic TCP/UDP/DNS/QUIC/ARP/ICMP/IPv6 frames and runs them through the real `FrameParser`         | none |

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

The filter is parsed on every keystroke. An error turns the field red and shows its position. A valid filter is applied after a 250 ms debounce and pushed on the undo stack.

## Live stream protocol

Both server implementations speak the same protocol. Every message, in both directions, is a **length-prefixed frame**:

```
 ┌──────────────┬───────────────────────────────┐
 │ u32 length BE│ payload (UTF-8, ≤ 16 MiB)     │
 └──────────────┴───────────────────────────────┘

 client                                  server
   │ ─────────── TCP connect ───────────▶  │
   │ ◀── {"type":"hello","auth":true} ──── │   auth=false when no secret is set
   │ ─── AUTH <jwt> ─────────────────────▶ │   HS256, iss=warehound,
   │ ◀── {"type":"authenticated",...} ──── │   aud=warehound-stream, scope ∋ stream:read
   │ ◀── {"type":"packets","items":[…]} ── │   one frame per 50 ms batch, encoded once
   │ ─── PING ───────────────────────────▶ │
   │ ◀── PONG ──────────────────────────── │
   │                                       │   no AUTH within 5 s  → closed
   │                                       │   > 4 MiB queued       → frames dropped
   │                                       │   > 32 MiB queued      → closed
```

Behind the reactor implementation: non-blocking `accept` and `recv` until `EAGAIN`. `EPOLLOUT` is registered only while the send buffer is non-empty, since a level-triggered writable fd would otherwise spin the loop. `MSG_NOSIGNAL` (Linux) and `SO_NOSIGPIPE` (macOS) stop a closed client from killing the process with `SIGPIPE`. The JWT check is constant-time, rejects `alg` other than HS256, and checks `exp`, `nbf`, `iss`, `aud` and scope.

## Build

```bash
# Ubuntu 24.04
sudo apt install ninja-build qt6-base-dev qt6-charts-dev libpcap-dev libgl1-mesa-dev
cmake --preset debug && cmake --build --preset debug && ctest --preset debug

# macOS (Homebrew)
brew install qt ninja libpcap
cmake --preset macos && cmake --build --preset macos && ctest --preset macos
```

| Option                         | Default | Meaning                                                     |
|--------------------------------|---------|-------------------------------------------------------------|
| `WAREHOUND_WITH_LIBSNIFFER`    | ON      | fetch libsniffer (pinned) and build the `libsniffer` backend |
| `WAREHOUND_BUILD_TESTS`        | ON      | QtTest suites                                               |
| `WAREHOUND_ENABLE_SANITIZERS`  | OFF     | ASan + UBSan (`--preset asan`)                              |
| `WAREHOUND_WITH_LIBKQUEUE`     | OFF     | Linux: also build/test the kqueue backend through libkqueue |

## Run

```bash
./WareHound                                   # GUI, last workspace restored
./WareHound --backend synthetic --start       # no privileges needed
sudo ./WareHound --backend rawsocket --interface eth0 --start

# Linux, without sudo:
sudo setcap cap_net_raw,cap_net_admin+eip ./WareHound
# macOS: pcap needs read access to /dev/bpf* (e.g. Wireshark's ChmodBPF), or run with sudo
```

Streaming with authentication:

```bash
export WAREHOUND_STREAM_SECRET=$(openssl rand -hex 32)
./WareHound --backend synthetic --start --stream reactor --stream-port 9555 &
export WAREHOUND_STREAM_TOKEN=$(./WareHound --mint-token vitah)
./wh-stream-client 127.0.0.1 9555            # prints one JSON document per frame
```

## Tests

| Suite                | Covers                                                                                  |
|----------------------|-----------------------------------------------------------------------------------------|
| `tst_frame_parser`   | TCP flags, VLAN, IPv6 extension headers, ARP, fragments, BSD loopback, every truncated prefix of a frame, `QBENCHMARK` |
| `tst_filter`         | data-driven: 16 expressions × 3 packets, error positions, canonical printing            |
| `tst_packet_model`   | `QAbstractItemModelTester` on model + proxy, eviction, stats, CSV escaping, implicit sharing |
| `tst_frame_codec`    | framing split at every boundary, size limit, JWT expiry/signature/audience, `alg:none`  |
| `tst_reactor`        | **each available backend** (epoll, poll, kqueue): dispatch, writable interest, removal inside a handler, `post`/`stop` from another thread |
| `tst_stream_servers` | **both servers**: streaming, AUTH before data, wrong scope, auth timeout, 8-client fan-out |
| `tst_capture`        | factory, synthetic end-to-end, batcher drops, real **AF_PACKET + epoll** capture on `lo` (root) |

CI (GitHub Actions) runs Linux Debug and ASan/UBSan with libkqueue, so all three reactor backends are tested on Linux. A second job builds and tests natively on macOS.

## Layout

```
cmake/          warnings + dependencies (libpcap, pinned libsniffer)
src/core/       Qt Core/Network only: packet, filter, model, stats, export, net
src/io/         POSIX reactor + reactor-based stream server
src/capture/    capture sources and factory
src/app/        Qt Widgets GUI
tests/          QtTest suites
tools/          wh-stream-client (no Qt)
```
