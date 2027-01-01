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

enum class Kind { Data, Ack, ConnReq, ConnAck, Fin, Lsa };
enum class Mode { Datagram, Virtual };
enum class Drop { Noise, Queue, NoRoute, Down, Ttl };

struct Packet {
    Kind kind = Kind::Data;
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
                LinkDown, LinkUp, NodeDown, NodeUp, Reroute, Converged };

struct Event {
    Ev type;
    double time = 0;
    int flow = 0, a = 0, b = 0;
    Drop why = Drop::Noise;
    bool quiet = false;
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
    void topologyChanged(int link);       // weight or type edited
    void stopFlows();

    const Routes &routes(int node);
    const std::vector<LinkState> &database(int node) const;
    int queued(int link) const;
    int activeFlows() const;
    bool idle() const { return flying.empty() && queuedTotal_ == 0 && activeFlows() == 0; }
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
    int queuedTotal_ = 0, lsaInAir_ = 0, nextFlow_ = 1;
    double loadClock_ = 0;
    bool flooding_ = false;
    Sample sample_;

    Flow *flow(int id);
    LinkState truth(const Link &l, int cost);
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
