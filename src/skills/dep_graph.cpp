// src/skills/dep_graph.cpp — YOU IMPLEMENT. Spec §6.2.

#include "skills/dep_graph.h"
#include <algorithm>
#include <unordered_set>

bool DepGraph::add_node(const std::string& name) {
    // TODO

    if (has_node(name)) {
        return false;
    }

    requires_[name] = {};

    return true;
}

bool DepGraph::add_edge(const std::string& from, const std::string& to) {
    // TODO

    if (!has_node(from)) {
        return false;
    }

    auto& edges = requires_[from];

    for (const std::string& edge : edges) {
        if (edge == to) {
            return false;
        }
    }

    edges.push_back(to);
    required_by_[to].push_back(from);

    return true;
}

bool DepGraph::has_node(const std::string& name) const {
    // TODO

    return requires_.find(name) != requires_.end();
}

std::size_t DepGraph::node_count() const noexcept {
    // TODO

    return requires_.size();
}

const std::vector<std::string>& DepGraph::requirements(const std::string& name) const {
    // TODO: return the stored list; for an unknown name return a reference
    // to an empty vector that outlives the call (e.g. a function-local
    // static const).

    static const std::vector<std::string> kNone;

    auto it = requires_.find(name);

    if (it == requires_.end()) {
        return kNone;
    }

    return it->second;
}

bool DepGraph::order_from(const std::string& root, std::vector<std::string>* out,
                          std::string* error) const {
    // TODO: DFS with three colors (white / gray = on the current path /
    // black = finished). Spec §6.2 gives the exact error strings, and
    // Appendix D traces the diamond.
    // Clues:
    //  * Keep a vector<string> path of the gray nodes: push_back when a node
    //    turns gray, pop_back when it turns black. When an edge reaches a
    //    gray node x, the cycle is the part of path from x to the end, then
    //    x again. Check yourself with a>b, a>c, c>a: the answer is
    //    "cycle: a -> c -> a" (b is already finished and must not appear).
    //  * Append a node to *out when it turns BLACK (after its requirements),
    //    never when it turns gray.
    //  * Order of checks for each edge: missing node, then gray (cycle),
    //    then white (visit). Black: skip, that is not a cycle.
    //  * Separators are exactly " -> " (space, dash, greater-than, space).

    if (!has_node(root)) {
        *error = "unknown: " + root;
        return false;
    }

    out->clear();

    std::unordered_map<std::string, int> color;
    std::vector<std::string> path;

    return dfs(root, color, path, out, error);
}

std::vector<std::string> DepGraph::dependents(const std::string& name) const {
    // TODO: BFS over the reversed edges.
    // Clues:
    //  * Mark `name` itself as seen before you start, so a cycle can't add
    //    it to the result.
    //  * The order is by (distance, name). Easiest: sort each BFS level
    //    alphabetically before appending it. Sorting the whole result by
    //    name alone loses the nearest-first order.
    //  * std::queue<std::pair<std::string, int>> (node, distance) works, or
    //    process one level (a vector) at a time.

    std::vector<std::string> result;
    std::unordered_set<std::string> seen;
    std::vector<std::string> level;

    seen.insert(name);
    level.push_back(name);

    while (!level.empty()) {
        std::vector<std::string> next;

        for (const std::string& node : level) {
            auto it = required_by_.find(node);

            if (it == required_by_.end()) {
                continue;
            }

            for (const std::string& dependent : it->second) {
                if (seen.insert(dependent).second) {
                    next.push_back(dependent);
                }
            }
        }

        std::sort(next.begin(), next.end());

        for (const std::string& node : next) {
            result.push_back(node);
        }

        level = next;
    }

    return result;
}

bool DepGraph::dfs(const std::string& node,
                   std::unordered_map<std::string, int>& color,
                   std::vector<std::string>& path,
                   std::vector<std::string>* out,
                   std::string* error) const {

    color[node] = 1;
    path.push_back(node);

    for (const std::string& req : requirements(node)) {
        if (!has_node(req)) {
            *error = "missing: " + req + " (required by " + node + ")";
            return false;
        }

        if (color[req] == 1) {
            *error = "cycle: ";

            auto it = std::find(path.begin(), path.end(), req);

            while (it != path.end()) {
                *error += *it + " -> ";
                ++it;
            }

            *error += req;

            return false;
        }

        if (color[req] == 0) {
            if (!dfs(req, color, path, out, error)) {
                return false;
            }
        }
    }

    color[node] = 2;
    path.pop_back();
    out->push_back(node);

    return true;
}