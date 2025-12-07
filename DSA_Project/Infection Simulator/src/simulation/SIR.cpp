#include "SIR.hpp"
#include <algorithm>
#include "../utils/Random.hpp"

using std::shuffle;
using std::vector;

SIRSimulation::SIRSimulation(Graph3D& g, const SIRParams& p) 
    : graph(g), params(p) { }

void SIRSimulation::initializeInfected(int num_initial) {
    infected_nodes.clear();
    int n = static_cast<int>(graph.nodes.size());
    if (n == 0) {
        return;
    }

    if (num_initial < 0) {
        num_initial = 0;
    }
    if (num_initial > n) {
        num_initial = n;
    }

    vector<int> indices(n);
    for (int i = 0; i < n; ++i) {
        indices[i] = i;
        graph.nodes[i].state = SUSCEPTIBLE;
        graph.nodes[i].time_infected = 0;
    }
    shuffle(indices.begin(), indices.end(), globalRng());

    for (int i = 0; i < num_initial; ++i) {
        int node = indices[i];
        graph.nodes[node].state = INFECTED;
        graph.nodes[node].time_infected = 0;
        infected_nodes.push_back(node);
    }
}

void SIRSimulation::step() {
    vector<int> newly_infected;

    // Spread infection along edges
    for (int u : infected_nodes) {
        for (int v : graph.adj[u]) {
            if (graph.nodes[v].state == SUSCEPTIBLE) {
                if (chance(params.infection_prob)) {
                    newly_infected.push_back(v);
                }
            }
        }
    }

    // Update newly infected
    for (int v : newly_infected) {
        graph.nodes[v].state = INFECTED;
        graph.nodes[v].time_infected = 0;
    }

    // Update infection time and recover nodes
    vector<int> still_infected;
    for (int u : infected_nodes) {
        graph.nodes[u].time_infected++;
        if (graph.nodes[u].time_infected >= params.recovery_time) {
            graph.nodes[u].state = RECOVERED;
        } else {
            still_infected.push_back(u);
        }
    }

    infected_nodes = still_infected;
    infected_nodes.insert(infected_nodes.end(), newly_infected.begin(), newly_infected.end());
}

bool SIRSimulation::finished() const {
    return infected_nodes.empty();
}

const Graph3D& SIRSimulation::getGraph() const {
    return graph;
}
