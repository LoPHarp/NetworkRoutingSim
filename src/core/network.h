#pragma once
#include <random>
#include <string>
#include <vector>

// Topology of the network: routers and the cables between them. No Qt here.
namespace net {

struct Node {
    int id = 0;
    double x = 0, y = 0;
    int region = 0;
    bool up = true;
};

struct Link {
    int id = 0;
    int a = 0, b = 0;
    int weight = 10;
    bool half = false;   // half duplex: one shared channel for both directions
    bool up = true;
    int other(int node) const { return node == a ? b : a; }
};

class Network {
public:
    std::vector<Node> nodes;
    std::vector<Link> links;

    int addNode(double x, double y, int region = 0);
    int addLink(int a, int b, int weight, bool half);   // 0 if refused
    void removeNode(int id);
    void removeLink(int id);
    void clear();

    Node *node(int id);
    const Node *node(int id) const;
    Link *link(int id);
    const Link *link(int id) const;
    Link *between(int a, int b);
    std::vector<int> linksOf(int node) const;
    bool usable(const Link &l) const;   // the cable and both routers are alive

    void generate(int regions, int perRegion, std::mt19937 &rng);
    std::string toJson() const;
    bool fromJson(const std::string &text);

private:
    int nextNode_ = 1;
    int nextLink_ = 1;
};

// What one router believes about a link (its link-state database).
struct LinkState {
    int seq = 0;
    bool up = false;
    int cost = 0;
    bool known = false;
};

enum class Metric { Cost, Hops, Load };

struct Routes {
    std::vector<int> dist;     // by node id, -1 = unreachable
    std::vector<int> parent;   // by node id, 0 = none
    std::vector<int> order;    // nodes in the order Dijkstra settled them
    std::vector<int> pathTo(int dst) const;
    int nextHop(int src, int dst) const;
};

Routes dijkstra(const Network &n, const std::vector<LinkState> &db, int src, Metric metric);

} // namespace net
