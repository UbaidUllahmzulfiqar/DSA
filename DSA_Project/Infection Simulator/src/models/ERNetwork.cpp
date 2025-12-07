#include "ERNetwork.hpp"
#include "../utils/Random.hpp"

Graph3D ERNetwork::generate(int n, float p) {
    if (n <= 0) {
        return Graph3D();
    }

    if (p < 0.0f) {
        p = 0.0f;
    } else if (p > 1.0f) {
        p = 1.0f;
    }

    Graph3D g(n);
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            if (chance(p)) {
                g.addEdge(i, j);
            }
        }
    }

    return g;
}
