#pragma once
#include "../core/Graph3d.hpp"
#include <vector>

using std::vector;

struct SIRParams {
    float infection_prob;   // Probability per edge [0,1]
    int recovery_time;      // Timesteps until recovery
};

class SIRSimulation {
public:
    SIRSimulation(Graph3D& graph, const SIRParams& params);

    // Initialize with random initially infected nodes
    void initializeInfected(int num_initial_infected);

    // Run one timestep of the simulation
    void step();

    // Check if simulation is finished (no infected nodes left)
    bool finished() const;

    // Accessors
    const Graph3D& getGraph() const;

private:
    Graph3D& graph;
    SIRParams params;
    vector<int> infected_nodes;  // currently infected
};
