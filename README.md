# Network Routing Simulator 2.0

A living map of a computer network: routers learn the topology from each other, Dijkstra picks the paths, packets fly along the cables, cables break and the network finds a way around.

![Main window](screenshots/main.png)

## What it does

- **Routers, switches, computers and servers**, each with an IP address.
- **Router console.** `ping`, `traceroute`, `show ip route`, `show ip interface`, `show neighbors`, `shutdown` and `no shutdown`.
- **Packet inspector.** Click a flying packet to see its Ethernet, IP and transport headers.
- **RIP and OSPF.** Switch the protocol, or compare both on the same network: start-up time, recovery after a cut, traffic and path.
- **Link-state routing.** Every router keeps its own database. Watch the messages spread, then run Dijkstra step by step.
- **Two ways to send.** Datagrams (routed hop by hop, lost means lost) and a virtual circuit (handshake, sliding window, acknowledgements, retransmission).
- **Three route metrics.** Link cost, number of hops, or load-aware cost that steers around busy cables.
- **Failures.** Cut a cable or switch off a router during a transfer, or turn on random failures.
- **Background traffic** with queues, congestion and drops.
- **Live charts** of throughput, delay, delivered and lost packets, and the busiest cables.
- **Analysis charts** measured on a hidden copy of your network: packet size and line errors against overhead, time and delivery.
- **Editor.** Add, move and remove devices and cables, change weights and duplex mode, save and open networks, export results to CSV.
- Interface in English, Russian, Ukrainian and Greek.

![Analysis](screenshots/analysis.png)

## Build

Needs CMake, a C++17 compiler and Qt 6.4 or newer (Widgets, Quick, Quick Controls 2).

```sh
cmake -S . -B build
cmake --build build -j
./build/NetworkRoutingSim
ctest --test-dir build
```

The simulation itself (`src/core`) is plain C++ with no Qt, so it is tested on its own.

## Keys and mouse

`Enter` sends, `Space` pauses, `.` steps forward while paused. Right click cuts or repairs. The wheel zooms, dragging moves routers or the map.

The model of link-state routing sends messages only when something changes; periodic hello packets are not simulated.

## Version 1

The first version (course work for "Computer Networks", with the [report](docs/Report.pdf)) is on the `main` branch.
