#pragma once
#include "network.h"

#include <deque>
#include <map>
#include <set>

namespace net {

constexpr int HeaderBytes = 40;
constexpr int LsaBytes = 60;
constexpr int QueueLimit = 16;
constexpr double PropagationMsPerWeight = 12.0;
constexpr double BytesPerMs = 8.0;
constexpr int MaxRetries = 40;
constexpr double RipPeriodMs = 2500;
constexpr int RipInfinity = 16;
constexpr double ProbeTimeoutMs = 6000;

enum class Kind { Data, Ack, ConnReq, ConnAck, Fin, Lsa, Rip, Echo, EchoReply, TimeExceeded };
enum class Protocol { Ospf, Rip };
enum class Mode { Datagram, Virtual };
enum class Drop { Noise, Queue, NoRoute, Down, Ttl };

struct Packet {
    Kind kind = Kind::Data;
    int uid = 0;                      // to follow one packet on the screen
    std::vector<std::pair<int, int>> vector;   // RIP update: destination, hops
    int flow = 0, seq = 0, bytes = HeaderBytes;
    int src = 0, dst = 0;
    int from = 0, to = 0, link = 0;   // the hop in progress
    std::vector<int> route;           // fixed path, empty = routed hop by hop
    size_t hop = 0;
    int ttl = 64;
    double born = 0, depart = 0, arrive = 0, ready = 0;
    double lostAt = -1;               // share of the hop where noise kills it
    LinkState state;                  // payload of an LSA
    int about = 0;                    // link the LSA describes
};

struct Flow {
    int id = 0, src = 0, dst = 0;
    Mode mode = Mode::Datagram;
    int message = 0, mtu = 0, window = 4, total = 0;
    bool quiet = false;               // background traffic: not logged
    bool done = false, ok = false, connected = false;
    double start = 0, end = 0;
    int next = 1;                     // next new packet to send
    double nextAt = 0;                // datagrams leave one by one
    int delivered = 0, lost = 0, retransmits = 0;
    long long serviceBytes = 0, sentBytes = 0;
    std::vector<int> path;            // the circuit, or the last known best path
    std::set<int> acked, received;
    std::map<int, double> waiting;    // seq -> when to send it again (0 = the request)
    std::map<int, int> tries;
    int payload(int seq) const;
};

enum class Ev { FlowStart, Connected, Delivered, Lost, Retry, FlowDone, FlowFail,
                LinkDown, LinkUp, NodeDown, NodeUp, Reroute, Converged,
                Reply, TimeExceeded, ProbeLost, Passed };

struct Event {
    Ev type;
    double time = 0;
    int flow = 0, a = 0, b = 0;
    Drop why = Drop::Noise;
    bool quiet = false;
    double value = 0;    // round-trip time of a probe
};

struct RipEntry {
    int hops = RipInfinity;
    int via = 0;
    double heard = 0;
};

// Counters since the last takeSample() call; the live charts are drawn from them.
struct Sample {
    long long payload = 0, service = 0;   // bytes that crossed a cable
    long long goodput = 0;                // useful bytes that arrived
    int delivered = 0, lost = 0;
    double delaySum = 0;
};

class Sim {
public:
    explicit Sim(unsigned seed = 1);

    Network net;
    Metric metric = Metric::Cost;
    int errorPercent = 0;
    double now = 0;
    long long routingBytes = 0;   // sent by the routing protocol so far
    double lastChange = 0;        // when some router last changed its mind

    std::vector<Packet> flying;
    std::vector<Flow> flows;
    std::vector<Event> events;            // drained by the owner
    std::map<int, long long> linkBytes;   // total bytes per link
    std::map<int, double> linkLoad;       // 0..1, smoothed

    void reset();                         // new topology: every router knows everything
    void relearn();                       // forget all and flood link states again
    void step(double dt);
    int send(int src, int dst, Mode mode, int message, int mtu, int window, bool quiet = false);
    void setLinkUp(int link, bool up);
    void setNodeUp(int node, bool up);
    void setMetric(Metric m);
    void setProtocol(Protocol p);
    Protocol protocol() const { return protocol_; }
    // ping and traceroute: one echo with a lifetime, answered by Reply or TimeExceeded
    int probe(int src, int dst, int ttl = 64);
    std::vector<int> path(int src, int dst);   // the way a packet would go right now
    int nextHop(int at, int dst);
    int distance(int src, int dst);            // metric of that way, -1 if unreachable
    bool converging() const;
    void topologyChanged(int link);       // weight or type edited
    void stopFlows();

    const Routes &routes(int node);
    const std::vector<LinkState> &database(int node) const;
    int queued(int link) const;
    int activeFlows() const;
    bool idle() const;
    Sample takeSample();

private:
    std::mt19937 rng_;
    std::map<int, std::vector<LinkState>> db_;
    std::map<int, Routes> cache_;
    std::map<std::pair<int, int>, std::deque<Packet>> queue_;   // (link, direction)
    std::map<std::pair<int, int>, double> busy_;
    std::map<int, int> lsaSeq_;
    std::map<int, int> advertised_;       // cost currently announced for a link
    std::map<int, double> busyTime_;      // per link, in the current load window
    int queuedTotal_ = 0, lsaInAir_ = 0, nextFlow_ = 1, nextUid_ = 1, nextProbe_ = 1;
    Protocol protocol_ = Protocol::Ospf;
    std::map<int, std::map<int, RipEntry>> rip_;
    std::map<int, double> ripDue_;        // when a router sends its next update
    struct Probe { int src, dst; double sent; };
    std::map<int, Probe> probes_;
    double loadClock_ = 0;
    bool flooding_ = false;
    Sample sample_;

    Flow *flow(int id);
    LinkState truth(const Link &l, int cost);
    void ripInit(bool learnAll);
    void ripConnected(int node);
    void ripSend(int node);
    void ripReceive(const Packet &p);
    void ripTick();
    void ripChanged(int node);
    void sendProbeReply(const Packet &p, int from, Kind kind);
    void announce(int link);
    void learn(int node, int link, const LinkState &s, int exceptNeighbor);
    bool enqueue(Packet p, int from, int to, double at);
    void forward(Packet p, int at, double time);
    void arrive(Packet p);
    void drop(const Packet &p, Drop why, double time);
    void transmit();
    void sendData(Flow &f, int seq, double time);
    void sendControl(Flow &f, Kind kind, int seq, int from, int to, std::vector<int> route, double time);
    void pump(Flow &f, double time);
    void openCircuit(Flow &f, double time);
    void finish(Flow &f, bool ok, double time);
    double timeout(const Flow &f) const;
    void updateLoad();
};

} // namespace net
