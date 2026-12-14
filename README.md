# WareHound

A network packet analyzer written in **C++20 and Qt 6**. It captures live traffic and decodes it. You can filter it with a small expression language, explore it in a model/view table with statistics charts, export it, and **stream it to other programs over TCP**. The stream can be protected by a JWT.

The point of the project is to show, in one small codebase:

- the Qt practices worth knowing: model/view, implicit sharing, threads, `QUndoStack`, `QSettings`, QtTest;
- classic design patterns, in the names used by Ezust's *Introduction to Design Patterns in C++ with Qt*;
- systems networking without Qt: `epoll`, `kqueue`, `poll`, raw `AF_PACKET` sockets, a non-blocking libpcap, and a TCP server driven by a reactor.

![WareHound capturing on en0 with libpcap + kqueue: packet table, details tree and statistics panel](img/img_1.png)

---

## Architecture

```mermaid
flowchart TB
    subgraph APP["src/app · Qt Widgets"]
        direction LR
        MW["<b>MainWindow</b><br/>QAction · menus · toolbar<br/>QUndoStack · QSettings memento<br/><i>View</i>"]
        CC["<b>CaptureController</b><br/>Façade · MVC controller<br/>composition root"]
        MW --> CC
    end

    subgraph CAP["src/capture"]
        direction TB
        FAC["<b>CaptureBackendFactory</b><br/><i>Abstract Factory</i>"]
        ICS["<b>ICaptureSource</b><br/>interface"]
        RCS["<b>ReactorCaptureSource</b><br/><i>Template Method</i>"]
        LSN["<b>LibsnifferSource</b><br/><i>Adapter</i>"]
        SYN["<b>SyntheticSource</b><br/>generated frames"]
        RAW["<b>RawSocketSource</b><br/>AF_PACKET + epoll"]
        PCAP["<b>PcapReactorSource</b><br/>non-blocking libpcap"]
        BAT["<b>PacketBatcher</b><br/>flush every 50 ms"]
        FAC -. creates .-> ICS
        ICS --- RCS & LSN & SYN
        RCS --- RAW & PCAP
        RAW & PCAP & LSN & SYN --> BAT
    end

    subgraph NET["src/core/net · src/io"]
        direction TB
        ISP["<b>IStreamPublisher</b><br/>interface"]
        SS["<b>StreamServer</b><br/>QTcpServer acceptor<br/>+ N IoWorker QThreads"]
        RSS["<b>ReactorStreamServer</b><br/>POSIX sockets on Reactor"]
        FC["<b>FrameCodec</b><br/>JWT HS256 Verifier"]
        ISP --- SS & RSS
        SS & RSS --> FC
    end

    subgraph CORE["src/core"]
        direction LR
        PKT["<b>Packet</b><br/>QSharedData"]
        FP["<b>FrameParser</b>"]
        FE["<b>filter::Expression</b><br/>AST + <i>Visitor</i>"]
        TS["<b>TrafficStats</b>"]
        PTM["<b>PacketTableModel</b><br/>bounded ring"]
        PFP["<b>PacketFilterProxy</b>"]
        TV["<b>QTableView</b>"]
        EXP["<b>ExporterRegistry</b><br/><i>Factory Method</i><br/>CSV · text · JSON Lines → QSaveFile"]
        PTM --> PFP --> TV
        FE -. filters .-> PFP
    end

    subgraph IO["src/io · Strategy"]
        direction LR
        R["<b>Reactor</b>"]
        EP["EpollBackend<br/>Linux"]
        KQ["KqueueBackend<br/>macOS / BSD"]
        PL["PollBackend<br/>portable"]
        R --- EP & KQ & PL
    end

    CC --> FAC
    CC --> PTM
    CC --> ISP
    BAT == "QList#60;Packet#62;" ==> PTM
    BAT ==> TS
    BAT ==> ISP
    RCS -. runs on .-> R
    RSS -. runs on .-> R

    classDef app  fill:#dbeafe,stroke:#2563eb,color:#0f172a
    classDef cap  fill:#dcfce7,stroke:#16a34a,color:#0f172a
    classDef net  fill:#fef3c7,stroke:#d97706,color:#0f172a
    classDef core fill:#ede9fe,stroke:#7c3aed,color:#0f172a
    classDef io   fill:#fee2e2,stroke:#dc2626,color:#0f172a
    class MW,CC app
    class FAC,ICS,RCS,LSN,SYN,RAW,PCAP,BAT cap
    class ISP,SS,RSS,FC net
    class PKT,FP,FE,TS,PTM,PFP,TV,EXP core
    class R,EP,KQ,PL io
    style APP  fill:#eff6ff,stroke:#2563eb,color:#1e3a8a
    style CAP  fill:#f0fdf4,stroke:#16a34a,color:#14532d
    style NET  fill:#fffbeb,stroke:#d97706,color:#78350f
    style CORE fill:#f5f3ff,stroke:#7c3aed,color:#4c1d95
    style IO   fill:#fef2f2,stroke:#dc2626,color:#7f1d1d
```

Thick arrows carry packet batches, thin arrows are calls, plain lines join an interface to its implementations, and dotted arrows mean "creates", "filters" or "runs on".

<details>
<summary>Plain-text version</summary>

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

</details>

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

## Capture backends

| Backend      | Platforms    | Mechanism                                         | Privileges    |
|--------------|--------------|---------------------------------------------------|---------------|
| `rawsocket`  | Linux        | `AF_PACKET` raw socket on an **epoll** reactor    | `CAP_NET_RAW` |
| `pcap`       | Linux, macOS | non-blocking libpcap on **epoll** / **kqueue**    | BPF access    |
| `libsniffer` | Linux, macOS | adapter over [libsniffer]'s map/reduce `Pipeline` | as `pcap`     |
| `synthetic`  | all          | generated frames through the real `FrameParser`   | none          |

- **rawsocket**: the BPF filter is compiled with `pcap_compile` and attached with `SO_ATTACH_FILTER`. Timestamps come from `SO_TIMESTAMPNS`, drops from `PACKET_STATISTICS`, promiscuous mode from `PACKET_ADD_MEMBERSHIP`.
- **pcap**: immediate mode. `pcap_get_selectable_fd` is registered with the reactor, and each wake-up runs `pcap_dispatch` for up to 512 packets.
- **libsniffer**: built from a pinned commit (`WAREHOUND_WITH_LIBSNIFFER`).
- **synthetic**: realistic TCP, UDP, DNS, QUIC, ARP, ICMP and IPv6 traffic, useful for demos and tests.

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
