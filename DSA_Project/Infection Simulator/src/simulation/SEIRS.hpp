#pragma once
#include "../core/Graph3d.hpp"
#include <vector>

using std::vector;

enum NodeSEIRSState { S_SEIRS, E_SEIRS, I_SEIRS, R_SEIRS };

struct SEIRSParams {
    float infection_prob;    // probability of infection per contact
    int incubation_time;     // timesteps in exposed state
    int infection_time;      // timesteps in infected state
    int immunity_time;       // timesteps in recovered state before becoming susceptible
};

struct NetworkAdaptationSettings {
    int structural_update_interval = 10;
    float rewire_fraction = 0.001f;
    int mutation_edges = 1;
    int gathering_interval = 14;
    int gathering_size = 12;
    float gathering_connection_probability = 0.4f;
    float gathering_infection_probability = 0.1f;
};

struct ExternalSeedingSettings {
    int reseed_interval = 60;
    int reseed_count = 2;
};

struct NodeDiseaseTimers {
    int incubation_target = 0;
    int infectious_target = 0;
    int immunity_target = 0;
};

struct SEIRSCompartmentCounts {
    int susceptible = 0;
    int exposed = 0;
    int infectious = 0;
    int recovered = 0;
};

class SEIRSSimulation {
public:
    SEIRSSimulation(Graph3D& graph,
                    const SEIRSParams& params,
                    NetworkAdaptationSettings adaptation = {},
                    ExternalSeedingSettings seeding = {});

    void initializeInfected(int num_initial_infected);

    // Run one timestep of the simulation
    void step();

    bool finished() const; // returns true if no nodes are E or I

    const Graph3D& getGraph() const;

    SEIRSCompartmentCounts getCompartmentCounts() const;

private:
    Graph3D& graph;
    SEIRSParams params;
    NetworkAdaptationSettings adaptation_settings;
    ExternalSeedingSettings seeding_settings;

    // Track nodes in each state
    vector<int> exposed_nodes;
    vector<int> infected_nodes;
    vector<int> recovered_nodes;
    vector<NodeSEIRSState> node_states; // mirrors the per-node SEIRS state
    vector<NodeDiseaseTimers> disease_timers;
    vector<Edge> temporary_edges;
    int steps_elapsed = 0;

    void debugValidateState() const;
    void sampleTimersForNode(int node_id, NodeSEIRSState next_state);
    int sampleIncubationDuration(int node_id) const;
    int sampleInfectiousDuration(int node_id) const;
    int sampleImmunityDuration(int node_id) const;
    void degradeInfectiousness();
    float infectionProbability(int infector, int target) const;
    void performNetworkMaintenance();
    void rewireFraction(float fraction);
    void mutateEdges(int addCount);
    void createGatheringCluster();
    void dismantleGatheringCluster();
    void reseedInfections(int count);
};
