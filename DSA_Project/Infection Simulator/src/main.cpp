#include "core/Graph3d.hpp"
#include "models/WSNetwork.hpp"
#include "simulation/SEIRS.hpp"
#include "utils/Epidemiology.hpp"
#include "utils/Random.hpp"
#include "ui/SimulationApp.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using std::cout;
using std::vector;

namespace {
// One timestep ~ 1 epidemiological day; tune contact weights around COVID-like targets.
constexpr float kHouseholdEdgeWeight = 1.5f;
constexpr float kCommunityEdgeMinWeight = 0.15f;
constexpr float kCommunityEdgeMaxWeight = 0.6f;
int sampleHouseholdSize() {
    const float roll = uniformFloat(0.0f, 1.0f);
    if (roll < 0.20f) {
        return 1;
    }
    if (roll < 0.45f) {
        return 2;
    }
    if (roll < 0.75f) {
        return 3;
    }
    if (roll < 0.92f) {
        return 4;
    }
    return uniformInt(5, 7);
}

vector<vector<int>> assignHouseholds(Graph3D& graph) {
    vector<vector<int>> households;
    const int n = static_cast<int>(graph.nodes.size());
    if (n == 0) {
        return households;
    }

    vector<int> indices(n);
    for (int i = 0; i < n; ++i) {
        indices[i] = i;
    }
    shuffle(indices.begin(), indices.end(), globalRng());

    int cursor = 0;
    while (cursor < n) {
        int size = sampleHouseholdSize();
        if (cursor + size > n) {
            size = n - cursor;
        }
        vector<int> household;
        household.reserve(size);
        for (int k = 0; k < size; ++k) {
            const int node_id = indices[cursor + k];
            household.push_back(node_id);
            graph.nodes[node_id].household_id = static_cast<int>(households.size());
        }
        households.push_back(household);
        cursor += size;
    }

    return households;
}

void reinforceHouseholdEdges(Graph3D& graph, const vector<vector<int>>& households) {
    for (const auto& household : households) {
        for (size_t i = 0; i < household.size(); ++i) {
            for (size_t j = i + 1; j < household.size(); ++j) {
                const int u = household[i];
                const int v = household[j];
                graph.addEdge(u, v);
                graph.setEdgeWeight(u, v, kHouseholdEdgeWeight);
            }
        }
    }
}

void initializeSphericalLayout(Graph3D& graph) {
    const size_t n = graph.nodes.size();
    if (n == 0) {
        return;
    }
    constexpr float sqrt5 = 2.23606798f;
    constexpr float golden_angle = 3.14159265f * (3.0f - sqrt5);
    for (size_t i = 0; i < n; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
        const float radius = 0.3f + 0.7f * std::sqrt(t);
        const float theta = golden_angle * static_cast<float>(i);
        graph.nodes[i].x = radius * std::cos(theta);
        graph.nodes[i].y = radius * std::sin(theta);
        graph.nodes[i].z = uniformFloat(-0.5f, 0.5f);
    }
}
} // namespace

int main() {

    constexpr int wsDegree = 6;
    constexpr float wsRewire = 0.05f;
    auto firstBuildFlag = std::make_shared<bool>(true);
    auto scenarioBuilder = [firstBuildFlag](const SimulationParameterSet& params) -> SimulationBuilderResult {
        Graph3D base = WSNetwork::generate(params.population, wsDegree, wsRewire);
        const vector<vector<int>> households = assignHouseholds(base);

        for (const auto& edge : base.edges) {
            const bool same_household = (base.nodes[edge.u].household_id == base.nodes[edge.v].household_id);
            const float weight = same_household ? kHouseholdEdgeWeight
                                                : uniformFloat(kCommunityEdgeMinWeight, kCommunityEdgeMaxWeight);
            base.setEdgeWeight(edge.u, edge.v, weight);
        }

        reinforceHouseholdEdges(base, households);
        initializeSphericalLayout(base);

        SEIRSParams paramsLocal;
        paramsLocal.infection_prob = params.infectionProbability;
        paramsLocal.incubation_time = std::clamp(params.incubationPeriod, 1, 21);
        paramsLocal.infection_time = std::clamp(params.infectionDuration, 2, 35);
        paramsLocal.immunity_time = std::clamp(params.immunityDuration, 10, 1000);

        NetworkAdaptationSettings adaptation;
        adaptation.structural_update_interval = 10;
        adaptation.rewire_fraction = 0.001f;
        adaptation.mutation_edges = 1;
        adaptation.gathering_interval = 14;
        adaptation.gathering_size = 12;
        adaptation.gathering_connection_probability = 0.5f;
        adaptation.gathering_infection_probability = 0.15f;

        ExternalSeedingSettings seeding;
        seeding.reseed_interval = std::max(0, params.reseedInterval);
        seeding.reseed_count = std::max(0, params.reseedCount);

        if (*firstBuildFlag) {
            cout << "Startup mean degree: " << epi::computeMeanDegree(base) << "\n";
            *firstBuildFlag = false;
        }

        auto graphPtr = std::make_unique<Graph3D>(std::move(base));
        auto simPtr = std::make_unique<SEIRSSimulation>(*graphPtr, paramsLocal, adaptation, seeding);
        const int population = static_cast<int>(graphPtr->nodes.size());
        const int initialInfected = std::clamp(params.initialInfected, 1, std::max(1, population - 1));
        simPtr->initializeInfected(initialInfected);

        SimulationBuilderResult result;
        result.graph = std::move(graphPtr);
        result.simulation = std::move(simPtr);
        return result;
    };

    SimulationParameterSet initialParams;
    // COVID-like defaults: beta 0.30, incubation 5d, infectious 7d, immunity 120d.
    initialParams.population = 1000;
    initialParams.initialInfected = 5;
    initialParams.infectionProbability = 0.30f;
    initialParams.incubationPeriod = 5;
    initialParams.infectionDuration = 7;
    initialParams.immunityDuration = 120;
    initialParams.reseedInterval = 45;
    initialParams.reseedCount = 10;

    SimulationAppOptions uiOptions;
    uiOptions.maxTimesteps = 1000;
    uiOptions.stepIntervalSeconds = 0.08f;
    uiOptions.autoCloseOnCompletion = false;
    uiOptions.forceFullDuration = false;

    SimulationApp app(scenarioBuilder, initialParams, uiOptions);
    app.setStepCallback([](int t, const SEIRSCompartmentCounts& counts) {
        cout << "Timestep " << t
             << " | S: " << counts.susceptible
             << " | E: " << counts.exposed
             << " | I: " << counts.infectious
             << " | R: " << counts.recovered
             << "\n";
    });

        cout << "Configured COVID-like tuning: beta=" << initialParams.infectionProbability
            << ", incubation=" << initialParams.incubationPeriod
            << ", infectious=" << initialParams.infectionDuration
            << ", immunity=" << initialParams.immunityDuration
            << ", initial seeds=" << initialParams.initialInfected << "\n";
    cout << "Launching interactive visualization..." << std::endl;
    app.run();

    const SimulationTelemetry& telemetry = app.telemetry();
    const Graph3D* graph = app.currentGraph();
    const int steps_completed = telemetry.lastTimestep;

    if (app.reachedEnd() && steps_completed < uiOptions.maxTimesteps) {
        cout << "Simulation finished at timestep " << steps_completed << "\n";
    } else if (steps_completed >= uiOptions.maxTimesteps) {
        cout << "Reached maximum timesteps without finishing.\n";
    } else {
        cout << "Visualization window closed at timestep " << steps_completed << ".\n";
    }

        const epi::EpidemiologicalSummary summary = epi::buildEpidemiologicalSummary(telemetry, graph, app.currentParams());
        cout << "\n" << epi::formatEpidemiologicalSummary(summary);
    return 0;
}
