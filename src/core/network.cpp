#include "network.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <sstream>

namespace net {

int Network::addNode(double x, double y, int region)
{
    nodes.push_back({nextNode_, x, y, region, true});
    return nextNode_++;
}

int Network::addLink(int a, int b, int weight, bool half)
{
    if (a == b || !node(a) || !node(b) || between(a, b))
        return 0;
    links.push_back({nextLink_, a, b, std::clamp(weight, 1, 99), half, true});
    return nextLink_++;
}

void Network::removeNode(int id)
{
    links.erase(std::remove_if(links.begin(), links.end(),
                               [id](const Link &l) { return l.a == id || l.b == id; }), links.end());
    nodes.erase(std::remove_if(nodes.begin(), nodes.end(),
                               [id](const Node &n) { return n.id == id; }), nodes.end());
}

void Network::removeLink(int id)
{
    links.erase(std::remove_if(links.begin(), links.end(),
                               [id](const Link &l) { return l.id == id; }), links.end());
}

void Network::clear()
{
    nodes.clear();
    links.clear();
    nextNode_ = nextLink_ = 1;
}

Node *Network::node(int id)
{
    for (auto &n : nodes)
        if (n.id == id) return &n;
    return nullptr;
}

const Node *Network::node(int id) const { return const_cast<Network *>(this)->node(id); }

Link *Network::link(int id)
{
    for (auto &l : links)
        if (l.id == id) return &l;
    return nullptr;
}

const Link *Network::link(int id) const { return const_cast<Network *>(this)->link(id); }

Link *Network::between(int a, int b)
{
    for (auto &l : links)
        if ((l.a == a && l.b == b) || (l.a == b && l.b == a)) return &l;
    return nullptr;
}

std::vector<int> Network::linksOf(int id) const
{
    std::vector<int> out;
    for (const auto &l : links)
        if (l.a == id || l.b == id) out.push_back(l.id);
    return out;
}

bool Network::usable(const Link &l) const
{
    const Node *a = node(l.a), *b = node(l.b);
    return l.up && a && b && a->up && b->up;
}

// Course-work task: 3 regional networks of at least 9 routers,
// average degree about 2.5, link weights from a fixed set.
void Network::generate(int regions, int perRegion, std::mt19937 &rng)
{
    static const int weights[] = {3, 5, 6, 7, 8, 10, 11, 15, 18, 21};
    clear();
    regions = std::clamp(regions, 1, 5);
    perRegion = std::clamp(perRegion, 4, 14);
    auto rnd = [&rng](int n) { return int(rng() % unsigned(n)); };
    auto connect = [&](int a, int b) { addLink(a, b, weights[rnd(10)], rnd(100) < 25); };

    const double pi = std::acos(-1.0);
    const double ring = regions == 1 ? 0 : (regions <= 3 ? 400 : 480);
    std::vector<std::vector<int>> groups;
    for (int r = 0; r < regions; ++r) {
        const double dir = -pi / 2 + 2 * pi * r / regions + (regions == 2 ? pi / 2 : 0);
        const double cx = ring * 1.35 * std::cos(dir), cy = ring * 0.85 * std::sin(dir);
        std::vector<int> ids;
        for (int i = 0; i < perRegion; ++i) {
            // an ellipse with a little noise keeps routers readable
            const double a = 2 * pi * i / perRegion + r;
            const double k = (i % 3 == 2) ? 0.45 : 1.0;
            ids.push_back(addNode(cx + std::cos(a) * 215 * k + rnd(45) - 22,
                                  cy + std::sin(a) * 160 * k + rnd(45) - 22, r));
        }
        for (int i = 0; i < perRegion; ++i)
            connect(ids[i], ids[(i + 1) % perRegion]);
        int chords = perRegion / 4;
        for (int tries = 0; chords > 0 && tries < 50; ++tries) {
            const int i = rnd(perRegion), j = (i + 2 + rnd(perRegion - 3)) % perRegion;
            const size_t before = links.size();
            connect(ids[i], ids[j]);
            if (links.size() != before) --chords;
        }
        groups.push_back(ids);
    }
    // two gateways between neighbouring regions, so one cut never isolates a region
    for (int r = 0; r < regions && regions > 1; ++r) {
        const auto &from = groups[r], &to = groups[(r + 1) % regions];
        for (int k = 0; k < (regions == 2 && r == 1 ? 0 : 2); ++k) {
            int bestA = 0, bestB = 0;
            double best = 1e18;
            for (int a : from)
                for (int b : to) {
                    const Node *na = node(a), *nb = node(b);
                    bool taken = false;
                    for (int l : linksOf(a)) taken |= node(link(l)->other(a))->region != na->region;
                    for (int l : linksOf(b)) taken |= node(link(l)->other(b))->region != nb->region;
                    const double d = std::hypot(na->x - nb->x, na->y - nb->y);
                    if (!taken && d < best) { best = d; bestA = a; bestB = b; }
                }
            if (bestA) connect(bestA, bestB);
        }
    }
}

std::string Network::toJson() const
{
    std::ostringstream o;
    o << "{\n \"nodes\": [";
    for (size_t i = 0; i < nodes.size(); ++i)
        o << (i ? "," : "") << "\n  [" << nodes[i].id << ", " << int(std::lround(nodes[i].x)) << ", "
          << int(std::lround(nodes[i].y)) << ", " << nodes[i].region << "]";
    o << "\n ],\n \"links\": [";
    for (size_t i = 0; i < links.size(); ++i)
        o << (i ? "," : "") << "\n  [" << links[i].a << ", " << links[i].b << ", " << links[i].weight
          << ", " << (links[i].half ? 1 : 0) << "]";
    o << "\n ]\n}\n";
    return o.str();
}

bool Network::fromJson(const std::string &text)
{
    // The format is two arrays of four-number rows, nothing else.
    auto rows = [&text](const std::string &key, std::vector<std::vector<int>> &out) {
        size_t p = text.find("\"" + key + "\"");
        if (p == std::string::npos) return false;
        p = text.find('[', p);
        if (p == std::string::npos) return false;
        int depth = 0;
        std::string num;
        for (; p < text.size(); ++p) {
            const char c = text[p];
            if (c == '[') { if (++depth == 2) out.emplace_back(); }
            else if ((c >= '0' && c <= '9') || c == '-') num += c;
            else {
                if (!num.empty() && depth == 2) {
                    if (num.size() > 7 || num == "-") return false;
                    out.back().push_back(std::stoi(num));
                }
                num.clear();
                if (c == ']' && --depth == 0) return true;
            }
        }
        return false;
    };
    std::vector<std::vector<int>> ns, ls;
    if (!rows("nodes", ns) || !rows("links", ls) || ns.size() > 200 || ls.size() > 600)
        return false;
    Network n;
    for (const auto &r : ns) {
        if (r.size() != 4 || r[0] < 1 || r[0] > 999 || n.node(r[0])) return false;
        n.nodes.push_back({r[0], double(r[1]), double(r[2]), r[3], true});
        n.nextNode_ = std::max(n.nextNode_, r[0] + 1);
    }
    for (const auto &r : ls)
        if (r.size() != 4 || !n.addLink(r[0], r[1], r[2], r[3] != 0)) return false;
    *this = n;
    return true;
}

std::vector<int> Routes::pathTo(int dst) const
{
    if (dst <= 0 || dst >= int(dist.size()) || dist[dst] < 0) return {};
    std::vector<int> path;
    for (int v = dst; v; v = parent[v]) path.push_back(v);
    std::reverse(path.begin(), path.end());
    return path;
}

int Routes::nextHop(int src, int dst) const
{
    if (src == dst || dst <= 0 || dst >= int(dist.size()) || dist[dst] < 0) return 0;
    int v = dst;
    while (v && parent[v] != src) v = parent[v];
    return v;
}

Routes dijkstra(const Network &n, const std::vector<LinkState> &db, int src, Metric metric)
{
    int top = 0;
    for (const auto &v : n.nodes) top = std::max(top, v.id);
    Routes r;
    r.dist.assign(top + 1, -1);
    r.parent.assign(top + 1, 0);
    if (src <= 0 || src > top) return r;

    std::vector<std::vector<std::pair<int, int>>> adj(top + 1);
    for (const auto &l : n.links) {
        if (l.id >= int(db.size()) || !db[l.id].known || !db[l.id].up) continue;
        const int w = metric == Metric::Hops ? 1 : db[l.id].cost;
        adj[l.a].push_back({l.b, w});
        adj[l.b].push_back({l.a, w});
    }
    using Item = std::pair<int, int>;   // distance, node
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
    std::vector<bool> done(top + 1, false);
    r.dist[src] = 0;
    q.push({0, src});
    while (!q.empty()) {
        const int v = q.top().second;
        q.pop();
        if (done[v]) continue;
        done[v] = true;
        r.order.push_back(v);
        for (const auto &[to, w] : adj[v]) {
            const int d = r.dist[v] + w;
            if (!done[to] && (r.dist[to] < 0 || d < r.dist[to])) {
                r.dist[to] = d;
                r.parent[to] = v;
                q.push({d, to});
            }
        }
    }
    return r;
}

} // namespace net
