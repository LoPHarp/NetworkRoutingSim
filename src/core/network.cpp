#include "network.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <queue>
#include <sstream>

namespace net {

int Network::addNode(double x, double y, int region, Device type)
{
    nodes.push_back({nextNode_, x, y, region, true, type});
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
void Network::generate(int regions, int perRegion, std::mt19937 &rng, bool hosts)
{
    static const int weights[] = {3, 5, 6, 7, 8, 10, 11, 15, 18, 21};
    clear();
    regions = std::clamp(regions, 1, 5);
    perRegion = std::clamp(perRegion, 4, 14);
    auto rnd = [&rng](int n) { return int(rng() % unsigned(n)); };
    auto connect = [&](int a, int b) { addLink(a, b, weights[rnd(10)], rnd(100) < 25); };

    const double pi = std::acos(-1.0);
    const double ring = regions == 1 ? 0 : (regions <= 3 ? (hosts ? 330 : 400) : 480);
    const double rx = hosts && perRegion < 8 ? 175 : 215, ry = hosts && perRegion < 8 ? 125 : 160;
    std::vector<std::vector<int>> groups;
    for (int r = 0; r < regions; ++r) {
        const double dir = -pi / 2 + 2 * pi * r / regions + (regions == 2 ? pi / 2 : 0);
        const double cx = ring * 1.35 * std::cos(dir), cy = ring * 0.85 * std::sin(dir);
        std::vector<int> ids;
        for (int i = 0; i < perRegion; ++i) {
            // an ellipse with a little noise keeps routers readable
            const double a = 2 * pi * i / perRegion + r;
            const double k = (i % 3 == 2 && perRegion > 7) ? 0.45 : 1.0;
            ids.push_back(addNode(cx + std::cos(a) * rx * k + rnd(45) - 22,
                                  cy + std::sin(a) * ry * k + rnd(45) - 22, r));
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
    if (!hosts) return;
    for (int r = 0; r < regions; ++r) {
        double cx = 0, cy = 0;
        for (int a : groups[r]) { cx += node(a)->x / groups[r].size(); cy += node(a)->y / groups[r].size(); }
        double sx, sy;
        if (regions == 3) {   // the free corners of the picture
            static const double at[3][2] = {{330, -60}, {160, -275}, {-100, -290}};
            sx = cx + at[r][0];
            sy = cy + at[r][1];
        } else {
            const double len = std::max(1.0, std::hypot(cx, cy));
            sx = cx + (len < 2 ? 330 : cx / len * 300);
            sy = cy + (len < 2 ? 0 : cy / len * 230);
        }
        int nearest = groups[r][0];
        for (int a : groups[r])
            if (std::hypot(node(a)->x - sx, node(a)->y - sy) < std::hypot(node(nearest)->x - sx, node(nearest)->y - sy))
                nearest = a;
        const int sw = addNode(sx, sy, r, Device::Switch);
        addLink(sw, nearest, 1, false);
        addLink(addNode(sx - 105, sy - 75, r, Device::Pc), sw, 1, false);
        addLink(addNode(sx + 105, sy - 75, r, Device::Pc), sw, 1, false);
        addLink(addNode(sx, sy - 110, r, Device::Server), sw, 1, false);
    }
}

int Network::number(int id) const
{
    const Node *me = node(id);
    if (!me) return 0;
    int n = 1;
    for (const auto &v : nodes)
        n += v.type == me->type && v.id < id;
    return n;
}

std::string Network::name(int id) const
{
    const Node *n = node(id);
    if (!n) return "?";
    static const char *prefix[] = {"R", "SW", "PC", "SRV"};
    return prefix[int(n->type)] + std::to_string(number(id));
}

int Network::find(const std::string &text) const
{
    std::string want = text;
    for (char &c : want) c = char(std::toupper(static_cast<unsigned char>(c)));
    for (const auto &n : nodes)
        if (name(n.id) == want || ip(n.id) == want) return n.id;
    return 0;
}

// The nearest router, looking through switches only.
int Network::gateway(int id) const
{
    const Node *start = node(id);
    if (!start) return 0;
    if (start->type == Device::Router) return id;
    std::vector<int> queue{id};
    for (size_t i = 0; i < queue.size(); ++i)
        for (const auto &l : links) {
            if (l.a != queue[i] && l.b != queue[i]) continue;
            const int to = l.other(queue[i]);
            const Node *n = node(to);
            if (n->type == Device::Router) return to;
            if (n->type == Device::Switch && std::find(queue.begin(), queue.end(), to) == queue.end())
                queue.push_back(to);
        }
    return 0;
}

// Addressing plan: a LAN behind a switch is 192.168.<switch>.0/24 (router .1,
// switch .2, computers from .10, servers from .100), a host wired straight to a
// router gets 192.168.<100 + router>.0/24, router-to-router cables are 10.0.<link>.0/30.
std::string Network::ip(int id) const
{
    const Node *n = node(id);
    if (!n) return "";
    if (n->type == Device::Router) return "10.255.0." + std::to_string(number(id));
    int attached = 0;
    for (const auto &l : links)
        if (l.a == id || l.b == id) {
            const Node *o = node(l.other(id));
            if (n->type == Device::Switch ? o->type == Device::Router : (!o->host())) { attached = o->id; break; }
        }
    const Node *o = node(attached);
    if (n->type == Device::Switch) return "192.168." + std::to_string(number(id)) + ".2";
    const int net = o ? (o->type == Device::Switch ? number(o->id) : 100 + number(o->id)) : 0;
    const int base = n->type == Device::Server ? 100 : 10;
    return "192.168." + std::to_string(net) + "." + std::to_string(base + (number(id) - 1) % 90);
}

std::string Network::linkIp(int id, int linkId) const
{
    const Link *l = link(linkId);
    const Node *n = node(id);
    if (!l || !n) return "";
    if (n->type != Device::Router) return ip(id);
    const Node *o = node(l->other(id));
    if (o->type == Device::Switch) return "192.168." + std::to_string(number(o->id)) + ".1";
    if (o->host()) return "192.168." + std::to_string(100 + number(id)) + ".1";
    return "10.0." + std::to_string(l->id) + (id == l->a ? ".1" : ".2");
}

std::string Network::mac(int id) const
{
    char text[18];
    std::snprintf(text, sizeof text, "02:00:5E:00:%02X:%02X", (id >> 8) & 255, id & 255);
    return text;
}

std::string Network::toJson() const
{
    std::ostringstream o;
    o << "{\n \"nodes\": [";
    for (size_t i = 0; i < nodes.size(); ++i)
        o << (i ? "," : "") << "\n  [" << nodes[i].id << ", " << int(std::lround(nodes[i].x)) << ", "
          << int(std::lround(nodes[i].y)) << ", " << nodes[i].region << ", " << int(nodes[i].type) << "]";
    o << "\n ],\n \"links\": [";
    for (size_t i = 0; i < links.size(); ++i)
        o << (i ? "," : "") << "\n  [" << links[i].a << ", " << links[i].b << ", " << links[i].weight
          << ", " << (links[i].half ? 1 : 0) << "]";
    o << "\n ]\n}\n";
    return o.str();
}

bool Network::fromJson(const std::string &text)
{
    // The format is two arrays of number rows, nothing else.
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
        if ((r.size() != 4 && r.size() != 5) || r[0] < 1 || r[0] > 999 || n.node(r[0])) return false;
        const int type = r.size() == 5 ? r[4] : 0;
        if (type < 0 || type > 3) return false;
        n.nodes.push_back({r[0], double(r[1]), double(r[2]), r[3], true, Device(type)});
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
        if (v != src && n.node(v)->host()) continue;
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
