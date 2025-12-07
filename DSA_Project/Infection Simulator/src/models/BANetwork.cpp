#include "BANetwork.hpp"
#include "../utils/Random.hpp"
#include <algorithm>
#include <vector>

using std::shuffle;
using std::vector;

Graph3D BANetwork::generate(int n, int m) {
    if (n <= 0) {
        return Graph3D();
    }

    if (m <= 0) {
        m = 1;
    }
    if (m >= n) {
        m = n - 1;
    }

    Graph3D g;
    int seedCount = m;
    if (seedCount > n) {
        seedCount = n;
    }
    if (seedCount < 1) {
        seedCount = 1;
    }

    for (int i = 0; i < seedCount; ++i) {
        g.addNode();
    }

    for (int i = 0; i < seedCount; ++i) {
        for (int j = i + 1; j < seedCount; ++j) {
            g.addEdge(i, j);
        }
    }

    for (int newNode = seedCount; newNode < n; ++newNode) {
        g.addNode();
        vector<int> candidates(newNode);
        for (int idx = 0; idx < newNode; ++idx) {
            candidates[idx] = idx;
        }
        shuffle(candidates.begin(), candidates.end(), globalRng());
        int edgesToAdd = m;
        if (edgesToAdd > newNode) {
            edgesToAdd = newNode;
        }
        for (int edge = 0; edge < edgesToAdd; ++edge) {
            g.addEdge(newNode, candidates[edge]);
        }
    }

    return g;
}
