#include "WSNetwork.hpp"
#include "../utils/Random.hpp"
#include <vector>

using std::vector;

namespace {
    int pickRewiredNeighbor(Graph3D& graph, int source) {
        const int total = static_cast<int>(graph.nodes.size());
        vector<int> candidates;
        candidates.reserve(total);
        for (int v = 0; v < total; ++v) {
            if (v == source) {
                continue;
            }
            if (graph.hasEdge(source, v)) {
                continue;
            }
            candidates.push_back(v);
        }

        if (candidates.empty()) {
            return source;
        }

        const int index = uniformInt(0, static_cast<int>(candidates.size()) - 1);
        return candidates[index];
    }
}

Graph3D WSNetwork::generate(int n, int k, float beta) {
    if (n <= 0) {
        return Graph3D();
    }

    if (k < 0) {
        k = 0;
    }
    if (k >= n) {
        k = n - 1;
    }
    if (k % 2 != 0) {
        --k;
    }

    if (beta < 0.0f) {
        beta = 0.0f;
    } else if (beta > 1.0f) {
        beta = 1.0f;
    }

    Graph3D g(n);
    if (k == 0) {
        return g;
    }

    const int half = k / 2;
    for (int i = 0; i < n; ++i) {
        for (int offset = 1; offset <= half; ++offset) {
            int target = (i + offset) % n;
            if (chance(beta)) {
                int rewired = pickRewiredNeighbor(g, i);
                if (rewired != i) {
                    target = rewired;
                }
            }
            g.addEdge(i, target);
        }
    }

    return g;
}
