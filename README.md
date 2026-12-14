# WareHound

A network packet analyzer written in **C++20 and Qt 6**. It captures live traffic and decodes it. You can filter it with a small expression language, explore it in a model/view table with statistics charts, and export it.

The point of the project is to show, in one small codebase:

- the Qt practices worth knowing: model/view, implicit sharing, threads, `QUndoStack`, `QSettings`, QtTest;
- classic design patterns, in the names used by Ezust's *Introduction to Design Patterns in C++ with Qt*;
- systems programming without Qt: `epoll`, `kqueue`, `poll`, raw `AF_PACKET` sockets and a non-blocking libpcap behind one reactor.

![WareHound capturing on en0 with libpcap + kqueue: packet table, details tree and statistics panel](img/img_1.png)

---

## Architecture

One Model, two front-ends. The Qt Widgets app is built with **MVP**, the QML app with **MVVM**, and both sit on the same Model façade and the same shared presentation logic.

```
┌───────────── src/app  (Qt Widgets) ──────────────┐   ┌──────────── src/qml_app  (Qt Quick) ────────────┐
│ MainWindow : ICaptureView     Passive View (MVP) │   │ Main.qml · PacketTable · DetailsPane · StatsPane│
│  QAction menus/toolbar, QTableView, QtCharts     │   │  bindings to Capture.*         View (MVVM)      │
│  StatsPanel · PacketDetailsView                  │   │  ComboBox · TextField · TableView · Canvas      │
└──────────▲────────────────────┬──────────────────┘   └──────────▲────────────────────┬─────────────────┘
           │ show*()            │ on*() intents                   │ NOTIFY             │ WRITE / invoke
┌──────────┴────────────────────▼──────────────────┐   ┌──────────┴────────────────────▼─────────────────┐
│ CapturePresenter                     (MVP)       │   │ CaptureViewModel  Q_PROPERTY + Q_INVOKABLE      │
│  every UI decision; unit-tested with a FakeView  │   │  (MVVM); unit-tested through QMetaObject        │
└───────────────────────┬──────────────────────────┘   └───────────────────────┬─────────────────────────┘
                        │                                                      │
┌───────────────────────▼──────────── src/presentation (shared) ───────────────▼─────────────────────────┐
│ FilterSession   validate per keystroke · 250 ms debounce · QUndoStack of SetFilterCommand  (Command)   │
│ ControlsState · StatusLine   what is enabled, what the status bar says                                 │
│ SessionMemento  backend · interface · BPF · filter in QSettings, shared by both apps     (Memento)     │
│ describePacket  layer tree as plain data (Widgets QTreeWidget, QML ListView)             (Composite)   │
│ CaptureController   Model façade: capture, models, stats, export; injectable factory    (Façade)       │
└──────────┬───────────────────────────────────┬──────────────────────────────────┬──────────────────────┘
           │ creates                           │ owns                             │ owns
┌──────────▼─ src/capture ────────────┐  ┌───────▼────────────────── src/core ──────▼────────────────────┐
│ CaptureBackendFactory  (Abstract    │  │ PacketTableModel ─▶ FilterProxy ─▶ QTableView / TableView     │
│   Factory) → ICaptureSource         │  │ filter::Expression   AST + Visitor        (Interpreter)       │
│  ├─ LibsnifferSource    (Adapter)   │  │ TrafficStats · ExporterRegistry → QSaveFile  (Serializer)     │
│  └─ ReactorCaptureSource (Template  │  │ Packet (QSharedData, Flyweight) · FrameParser · hexDump       │
│       Method)                       │  └───────────────────────────────────────────────────────────────┘
│       ├─ RawSocketSource   AF_PACKET│  ┌─────────────────────────── src/io ────────────────────────────┐
│       └─ PcapReactorSource libpcap  │─▶│ io::Reactor   Strategy: epoll · kqueue · poll  (no Qt)        │
│ PacketBatcher   50 ms → QList       │  └───────────────────────────────────────────────────────────────┘
└─────────────────────────────────────┘
```

| Target                   | Depends on                      | Contents                                                     |
|--------------------------|---------------------------------|--------------------------------------------------------------|
| `warehound_core`         | Qt Core, Gui                    | packet, parser, filter DSL, model/proxy, stats, export       |
| `warehound_io`           | POSIX only                      | `Reactor` (epoll / kqueue / poll)                            |
| `warehound_capture`      | core, io, libpcap (libsniffer)  | capture sources, batcher, factory                            |
| `warehound_presentation` | capture, Qt Gui                 | controller, filter session, memento, MVP presenter, MVVM view-model |
| `WareHound`              | presentation, Widgets, Charts   | Widgets GUI (MVP view)                                       |
| `WareHoundQml`           | presentation, Quick, Controls 2 | QML GUI (MVVM view)                                          |

## MVC → MVP → MVVM

The same screen, three ways to split it. WareHound keeps Qt's Model/View for the packet table in all three, and differs in who owns the *UI logic*: what is enabled, what the filter field shows, what the status bar says.

```
 MVC (Qt Model/View)                 MVP (Passive View)                  MVVM
 ───────────────────                 ──────────────────                  ────
 ┌──────────┐ edits ┌────────────┐   ┌──────────┐ on*()  ┌───────────┐   ┌──────────┐ binds  ┌───────────┐
 │   View   │──────▶│ Controller │   │MainWindow│───────▶│ Presenter │   │   QML    │───────▶│ ViewModel │
 │ (widget) │       └─────┬──────┘   │  IView   │◀───────│           │   │   View   │◀───────│ Q_PROPERTY│
 └────▲─────┘             │          └──────────┘ show*()└─────┬─────┘   └──────────┘ NOTIFY └─────┬─────┘
      │ dataChanged ┌─────▼──────┐                             │                                   │
      └─────────────│   Model    │                       ┌─────▼─────┐                       ┌─────▼─────┐
                    └────────────┘                       │   Model   │                       │   Model   │
                                                         └───────────┘                       └───────────┘
 logic: inside the widget            logic: CapturePresenter             logic: CaptureViewModel
 test:  needs a running GUI          test:  with a FakeView              test:  via QObject::property()
```

**MVP (Widgets).** `MainWindow` implements `ICaptureView` (`showControls`, `showFilterState`, `showStatus`, …) and forwards intents (`onStartRequested`, `onFilterEdited`, …). Nothing in it decides anything. `tst_presenter` drives `CapturePresenter` with a recording `FakeView` and a fake capture source:

```
 FakeView ◀── show*() ── CapturePresenter ── start(options) ──▶ CaptureController ──▶ FakeSource
                                ▲                                                     deliver(3 tcp, 2 udp)
 test: onFilterEdited("(tcp") ──┘  → expect FilterState::Invalid at char 4, nothing applied
       onFilterEdited("dns"),  wait 250 ms → expect "Shown: 2 / 5", undo → "Shown: 5 / 5"
```

**MVVM (QML).** `CaptureViewModel` exposes `Q_PROPERTY`s with `NOTIFY` signals (Ezust: *QMetaObject, properties and reflection*) and `Q_INVOKABLE` commands. QML binds `text: Capture.filterText`, `enabled: Capture.canStart`, `model: Capture.packets` and never sees C++ types beyond those. `tst_view_model` checks the contract through `property()`/`setProperty()` and `QSignalSpy`, which is exactly what the QML engine uses.

Both front-ends save and restore the same `SessionMemento`, so a filter set in one app is there when you open the other.

### Patterns (Ezust, *Introduction to Design Patterns in C++ with Qt*)

| Pattern                  | Where                                                         |
|--------------------------|---------------------------------------------------------------|
| Model/View (MVC)         | `PacketTableModel` + `PacketFilterProxy` + `QTableView` / QML `TableView` |
| Observer                 | signals/slots between every layer; `NOTIFY` for QML bindings  |
| Façade                   | `CaptureController`                                           |
| Command                  | `SetFilterCommand` on `QUndoStack` (`mergeWith`), `QAction`   |
| Memento                  | `SessionMemento` and the Widgets layout, in `QSettings`       |
| Abstract Factory         | `CaptureBackendFactory` → `ICaptureSource`                    |
| Factory Method           | `ExporterRegistry`                                            |
| Composite                | `PacketLayer` tree, the `filter::Node` AST                    |
| Visitor / Interpreter    | `std::visit` over the filter AST                              |
| Serializer               | CSV / text / JSON Lines exporters                             |
| Reflection (QMetaObject) | `Q_PROPERTY` / `Q_INVOKABLE` / `Q_ENUM` of the view-model     |
| Flyweight                | `Packet` as `QSharedDataPointer`                              |
| Template Method, Strategy, Adapter | capture sources, reactor backends, libsniffer       |
| Dependency Injection     | `CaptureController(lister, factory)` for fake sources in tests |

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
sudo apt install ninja-build qt6-base-dev qt6-charts-dev qt6-declarative-dev libpcap-dev libgl1-mesa-dev \
     qml6-module-qtquick-controls qml6-module-qtquick-layouts qml6-module-qtquick-templates qml6-module-qtqml-workerscript
cmake --preset debug && cmake --build --preset debug && ctest --preset debug

# macOS (Homebrew)
brew install qt ninja libpcap
cmake --preset macos && cmake --build --preset macos && ctest --preset macos
```

| Option                         | Default | Meaning                                                      |
|--------------------------------|---------|--------------------------------------------------------------|
| `WAREHOUND_WITH_LIBSNIFFER`    | ON      | fetch libsniffer (pinned) and build the `libsniffer` backend |
| `WAREHOUND_BUILD_TESTS`        | ON      | QtTest suites                                                |
| `WAREHOUND_BUILD_QML`          | ON      | QML front-end (skipped if Qt Quick is not installed)         |
| `WAREHOUND_ENABLE_SANITIZERS`  | OFF     | ASan + UBSan (`--preset asan`)                               |
| `WAREHOUND_WITH_LIBKQUEUE`     | OFF     | Linux: also build/test the kqueue backend through libkqueue  |

## Run

```bash
./WareHound                                                   # GUI, last workspace restored
sudo ./WareHound --backend pcap --interface en0 --start       # macOS
sudo ./WareHound --backend rawsocket --interface eth0 --start # Linux
sudo ./WareHoundQml --start                                   # QML front-end, same session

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
src/presentation/  controller, filter session, memento; mvp/ presenter + view; mvvm/ view-model
src/app/        Qt Widgets GUI (MVP view)
src/qml_app/    QML GUI (MVVM view)
tests/          QtTest suites (incl. tst_presenter, tst_view_model)
```
