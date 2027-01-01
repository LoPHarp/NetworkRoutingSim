#pragma once
#include <random>
#include <string>
#include <vector>

// Topology of the network: routers and the cables between them. No Qt here.
namespace net {

enum class Device { Router, Switch, Pc, Server };

struct Node {
    int id = 0;
    double x = 0, y = 0;
    int region = 0;
    bool up = true;
    Device type = Device::Router;
    bool host() const { return type == Device::Pc || type == Device::Server; }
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

    int addNode(double x, double y, int region = 0, Device type = Device::Router);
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

    // with hosts: every region also gets a switch, two computers and a server
    void generate(int regions, int perRegion, std::mt19937 &rng, bool hosts = false);

    // Names and addresses follow from the topology, nothing is stored.
    int number(int node) const;                  // 1, 2, 3... within its device type
    std::string name(int node) const;            // R1, SW1, PC2, SRV1
    int find(const std::string &nameOrIp) const; // 0 if there is no such device
    int gateway(int node) const;                 // the router serving a host or switch
    std::string ip(int node) const;
    std::string linkIp(int node, int link) const; // address of the router interface on that cable
    std::string mac(int node) const;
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
