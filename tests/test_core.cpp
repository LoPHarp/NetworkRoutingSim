#include "sim.h"

#include <cstdio>

using namespace net;

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

static void run(Sim &s, double limit = 600000)
{
    for (double t = 0; t < limit && !s.idle(); t += 16) { s.step(16); s.events.clear(); }
}

static const Flow &last(const Sim &s) { return s.flows.back(); }

// 1 - 2 - 4 is cheap, 1 - 3 - 4 is expensive
static void diamond(Sim &s)
{
    s.net.clear();
    for (int i = 0; i < 4; ++i) s.net.addNode(i * 10, 0);
    s.net.addLink(1, 2, 3, false);
    s.net.addLink(2, 4, 3, false);
    s.net.addLink(1, 3, 10, false);
    s.net.addLink(3, 4, 10, true);
    s.reset();
}

int main()
{
    {   // shortest path by cost
        Sim s;
        diamond(s);
        CHECK((s.routes(1).pathTo(4) == std::vector<int>{1, 2, 4}));
        CHECK(s.routes(1).dist[4] == 6);
    }
    for (Mode m : {Mode::Datagram, Mode::Virtual}) {   // clean transfer
        Sim s;
        diamond(s);
        CHECK(s.send(1, 4, m, 1000, 240, 4));
        run(s);
        CHECK(last(s).done && last(s).ok && last(s).delivered == 5);
        CHECK(last(s).total == 5);
    }
    {   // noise: datagrams are lost but the transfer still ends
        Sim s(7);
        diamond(s);
        s.errorPercent = 30;
        s.send(1, 4, Mode::Datagram, 20000, 240, 4);
        run(s);
        CHECK(last(s).done && !last(s).ok && last(s).delivered + last(s).lost == last(s).total);
    }
    {   // noise: a virtual circuit delivers everything
        Sim s(7);
        diamond(s);
        s.errorPercent = 20;
        s.send(1, 4, Mode::Virtual, 20000, 540, 4);
        run(s);
        CHECK(last(s).done && last(s).ok && last(s).delivered == last(s).total && last(s).retransmits > 0);
    }
    for (Mode m : {Mode::Datagram, Mode::Virtual}) {   // cable cut during a transfer
        Sim s;
        diamond(s);
        s.send(1, 4, m, 20000, 540, 4);
        for (int i = 0; i < 30; ++i) s.step(16);
        s.setLinkUp(s.net.between(2, 4)->id, false);
        run(s);
        CHECK((s.routes(1).pathTo(4) == std::vector<int>{1, 3, 4}));
        CHECK(last(s).done);
        CHECK(m == Mode::Virtual ? last(s).ok : last(s).delivered + last(s).lost == last(s).total);
    }
    {   // routers learn the topology only from each other's messages
        Sim s;
        diamond(s);
        s.relearn();
        CHECK(s.routes(1).pathTo(4).size() != 3 || !s.database(1)[2].known);
        run(s, 20000);
        for (int n = 1; n <= 4; ++n)
            for (const auto &l : s.net.links) CHECK(s.database(n)[l.id].known);
    }
    {   // stopping transfers must not leave routers with half a map
        Sim s;
        diamond(s);
        s.relearn();
        s.stopFlows();
        run(s, 20000);
        for (int n = 1; n <= 4; ++n)
            for (const auto &l : s.net.links) CHECK(s.database(n)[l.id].known);
    }
    {   // dead router
        Sim s;
        diamond(s);
        s.setNodeUp(2, false);
        run(s, 20000);
        CHECK((s.routes(1).pathTo(4) == std::vector<int>{1, 3, 4}));
        s.setNodeUp(2, true);
        run(s, 20000);
        CHECK((s.routes(1).pathTo(4) == std::vector<int>{1, 2, 4}));
    }
    for (Protocol proto : {Protocol::Ospf, Protocol::Rip}) {   // devices, addresses, ping, traceroute
        std::mt19937 rng(5);
        Sim s(1);
        s.net.generate(3, 6, rng, true);
        s.reset();
        s.setProtocol(proto);
        const int pc1 = s.net.find("PC1"), srv = s.net.find("srv3");
        CHECK(pc1 && srv && s.net.nodes.size() == 30);
        CHECK(s.net.ip(pc1) == "192.168.1.10" && s.net.find("192.168.1.10") == pc1);
        CHECK(s.net.gateway(pc1) && s.net.node(s.net.gateway(pc1))->type == Device::Router);
        const auto way = s.path(pc1, srv);
        CHECK(way.size() > 3);
        for (size_t i = 1; i + 1 < way.size(); ++i) CHECK(!s.net.node(way[i])->host());
        CHECK(s.send(pc1, srv, Mode::Virtual, 4000, 250, 4));
        run(s);
        CHECK(last(s).ok);
        auto first = [&](int id) {
            for (int i = 0; i < 2000; ++i) {
                s.step(16);
                for (const auto &e : s.events)
                    if (e.flow == id && (e.type == Ev::Reply || e.type == Ev::TimeExceeded || e.type == Ev::ProbeLost)) {
                        const Event copy = e;
                        s.events.clear();
                        return copy;
                    }
                s.events.clear();
            }
            return Event{Ev::FlowFail};
        };
        const Event hop = first(s.probe(pc1, srv, 1));
        CHECK(hop.type == Ev::TimeExceeded && hop.a == s.net.gateway(pc1));
        const Event pong = first(s.probe(pc1, srv));
        CHECK(pong.type == Ev::Reply && pong.a == srv && pong.value > 0);
        Network copy;
        CHECK(copy.fromJson(s.net.toJson()) && copy.name(pc1) == "PC1");
    }
    {   // RIP picks fewer hops, learns from scratch and recovers from a cut
        Sim s(2);
        s.net.clear();
        for (int i = 0; i < 5; ++i) s.net.addNode(i * 10, 0);
        s.net.addLink(1, 2, 1, false);
        s.net.addLink(2, 3, 1, false);
        s.net.addLink(3, 5, 1, false);
        s.net.addLink(1, 4, 20, false);
        s.net.addLink(4, 5, 20, false);
        s.reset();
        s.setProtocol(Protocol::Rip);
        CHECK((s.path(1, 5) == std::vector<int>{1, 4, 5}));
        s.relearn();
        CHECK(s.path(1, 5).empty());
        auto wait = [&](double ms) { for (double t = 0; t < ms; t += 16) { s.step(16); s.events.clear(); } };
        wait(30000);
        CHECK((s.path(1, 5) == std::vector<int>{1, 4, 5}));
        CHECK(!s.converging() && s.routingBytes > 0);
        s.setLinkUp(s.net.between(4, 5)->id, false);
        wait(30000);
        CHECK((s.path(1, 5) == std::vector<int>{1, 2, 3, 5}));
        s.setNodeUp(5, false);
        wait(60000);
        CHECK(s.path(1, 5).empty());   // counting to infinity ends
    }
    {   // generator and file format; stress with load metric and random cuts
        std::mt19937 rng(3);
        for (int round = 0; round < 20; ++round) {
            Sim s{unsigned(round)};
            s.net.generate(3, 9, rng);
            s.reset();
            CHECK(s.net.nodes.size() == 27);
            for (const auto &n : s.net.nodes) CHECK(!s.routes(1).pathTo(n.id).empty());
            Network copy;
            CHECK(copy.fromJson(s.net.toJson()) && copy.links.size() == s.net.links.size());
            s.setMetric(Metric::Load);
            s.errorPercent = 10;
            for (int i = 0; i < 12; ++i)
                s.send(1 + rng() % 27, 1 + rng() % 27, i % 2 ? Mode::Virtual : Mode::Datagram, 5000, 300, 4, true);
            for (int i = 0; i < 3000; ++i) {
                s.step(16);
                s.events.clear();
                if (i % 200 == 50) {
                    const auto &l = s.net.links[rng() % s.net.links.size()];
                    s.setLinkUp(l.id, !l.up);
                }
            }
            s.setMetric(Metric::Cost);
            run(s);
            CHECK(s.activeFlows() == 0);
        }
        Network bad;
        CHECK(!bad.fromJson("{}") && !bad.fromJson("{\"nodes\":[[1,2]],\"links\":[]}"));
    }
    std::printf(failed ? "%d checks failed\n" : "all checks passed\n", failed);
    return failed ? 1 : 0;
}
