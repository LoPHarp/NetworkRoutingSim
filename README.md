<div align="center">

**English** · [Русский](README.ru.md) · [Українська](README.uk.md) · [Ελληνικά](README.el.md)

<img src="media/icon.png" width="96" alt="">

# Network Routing Simulator

**A living map of a computer network: watch routers learn the way and packets travel it.**

![C++17](https://img.shields.io/badge/C%2B%2B17-2de2e6?style=flat-square&labelColor=040a12)
![Qt 6 Quick](https://img.shields.io/badge/Qt%206%20Quick-2de2e6?style=flat-square&labelColor=040a12)
![OSPF + RIP](https://img.shields.io/badge/OSPF%20%2B%20RIP-2de2e6?style=flat-square&labelColor=040a12)
![Linux](https://img.shields.io/badge/Linux-2de2e6?style=flat-square&labelColor=040a12)

<img src="media/en/demo.webp" width="100%" alt="Routers light up as packets pass">

[Video: from version 1 to version 2](media/en/demo.mp4)

</div>

## Why

Routing is hard to picture from a textbook. Here you see it happen: routers exchange what they know, choose paths, cables break and the network finds another way. It started as a university course work and grew into a small laboratory in the spirit of Packet Tracer.

## What is new in version 2

| Was (1.0) | Now (2.0) |
|---|---|
| Routers and cables | Routers, **switches, computers and servers** with IP addresses |
| A log of the transfer | A **router console**: ping, traceroute, show ip route, shutdown |
| Packets are pictures | **Click a packet** to read its Ethernet, IP and TCP/UDP headers |
| One way to find routes | **OSPF and RIP**, compared on the same network |
| Qt Widgets, Ukrainian | Qt Quick, **four languages**, live charts |

## What it can do

### Look inside a packet

<img src="media/en/packet.webp" width="100%" alt="Look inside a packet">

Pause, click any packet and read its headers. On the way the MAC addresses change at every hop and the TTL goes down at every router.

### The router console

<img src="media/en/console.webp" width="100%" alt="The router console">

Pick a device and type commands as on real equipment.

### Routers learn the network

<img src="media/en/exchange.webp" width="100%" alt="Routers learn the network">

Messages spread from router to router until everyone has the same map. Dijkstra can then be played step by step.

### RIP against OSPF

<img src="media/en/compare.webp" width="100%" alt="RIP against OSPF">

Start-up time, recovery after a cut cable, traffic and the chosen path, measured on a copy of your network.

**And the rest:** datagrams and a virtual circuit with a sliding window, three route metrics, cable cuts and random failures, background traffic, analysis charts, a network editor, CSV export.

## Build and run

CMake, a C++17 compiler and Qt 6.4 or newer (Widgets, Quick, Quick Controls 2).

```sh
cmake -S . -B build
cmake --build build -j
./build/NetworkRoutingSim
ctest --test-dir build
```

The simulation (`src/core`) is plain C++ without Qt and has its own tests.

## Keys and mouse

`Enter` sends, `Space` pauses, `.` steps forward while paused. Right click cuts or repairs. The wheel zooms, dragging moves devices or the map.

## About the model

This is a teaching model. Link-state routing sends messages only when something changes; periodic hello packets are not simulated.

## Version 1

The first version, course work for the subject “Computer Networks” with its [report](docs/Report.pdf), is on the `main` branch.
