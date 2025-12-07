#include "SEIRS.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <numeric>
#include "../utils/Random.hpp"

using std::shuffle;
using std::vector;

namespace {
int clampDuration(float value, int minimum, int maximum) {
    const int rounded = static_cast<int>(std::round(value));
    return std::max(minimum, std::min(maximum, rounded));
}
}

SEIRSSimulation::SEIRSSimulation(Graph3D& g,
                                 const SEIRSParams& p,
                                 NetworkAdaptationSettings adaptation,
                                 ExternalSeedingSettings seeding)
    : graph(g), params(p), adaptation_settings(adaptation), seeding_settings(seeding) {
    node_states.assign(graph.nodes.size(), S_SEIRS);
    disease_timers.assign(graph.nodes.size(), {});
    for (auto& node : graph.nodes) {
        node.state = SUSCEPTIBLE;
        node.time_infected = 0;
        node.infectiousness = 0.0f;
    }

    debugValidateState();
}

void SEIRSSimulation::initializeInfected(int num_initial) {
    exposed_nodes.clear();
    infected_nodes.clear();
    recovered_nodes.clear();
    temporary_edges.clear();
    steps_elapsed = 0;

    const int n = static_cast<int>(graph.nodes.size());
    if (n == 0) {
        node_states.clear();
        disease_timers.clear();
        return;
    }

    node_states.assign(n, S_SEIRS);
    disease_timers.assign(n, {});
    for (auto& node : graph.nodes) {
        node.state = SUSCEPTIBLE;
        node.time_infected = 0;
        node.infectiousness = 0.0f;
    }

    num_initial = std::max(0, std::min(num_initial, n));

    vector<int> indices(n);
    for (int i = 0; i < n; ++i) {
        indices[i] = i;
    }
    shuffle(indices.begin(), indices.end(), globalRng());

    for (int k = 0; k < num_initial; ++k) {
        const int node_id = indices[k];
        node_states[node_id] = I_SEIRS;
        graph.nodes[node_id].state = INFECTED;
        graph.nodes[node_id].time_infected = 0;
        graph.nodes[node_id].infectiousness = std::min(1.0f, 0.6f * graph.nodes[node_id].contact_factor);
        sampleTimersForNode(node_id, I_SEIRS);
        infected_nodes.push_back(node_id);
    }

    debugValidateState();
}

void SEIRSSimulation::step() {
    dismantleGatheringCluster();
    ++steps_elapsed;

    if (steps_elapsed % adaptation_settings.structural_update_interval == 0) {
        performNetworkMaintenance();
    }
    if (steps_elapsed % adaptation_settings.gathering_interval == 0) {
        createGatheringCluster();
    }

    if (seeding_settings.reseed_interval > 0 && seeding_settings.reseed_count > 0 && steps_elapsed > 0) {
        if (steps_elapsed % seeding_settings.reseed_interval == 0) {
            reseedInfections(seeding_settings.reseed_count);
        }
    }

    degradeInfectiousness();

    vector<int> current_infected = infected_nodes;
    vector<int> newly_exposed;

    for (int u : current_infected) {
        for (int v : graph.adj[u]) {
            if (node_states[v] == S_SEIRS) {
                const float probability = infectionProbability(u, v);
                if (chance(probability)) {
                    node_states[v] = E_SEIRS;
                    graph.nodes[v].state = SUSCEPTIBLE;
                    graph.nodes[v].time_infected = 0;
                    sampleTimersForNode(v, E_SEIRS);
                    newly_exposed.push_back(v);
                }
            }
        }
    }

    exposed_nodes.insert(exposed_nodes.end(), newly_exposed.begin(), newly_exposed.end());

    vector<int> newly_infected;
    vector<int> still_exposed;
    for (int u : exposed_nodes) {
        graph.nodes[u].time_infected++;
        const int incubation_target = disease_timers[u].incubation_target > 0
                                           ? disease_timers[u].incubation_target
                                           : params.incubation_time;
        if (graph.nodes[u].time_infected >= incubation_target) {
            node_states[u] = I_SEIRS;
            graph.nodes[u].state = INFECTED;
            graph.nodes[u].time_infected = 0;
            graph.nodes[u].infectiousness = std::min(1.0f, 0.7f * graph.nodes[u].contact_factor);
            sampleTimersForNode(u, I_SEIRS);
            newly_infected.push_back(u);
        } else {
            still_exposed.push_back(u);
        }
    }
    exposed_nodes.swap(still_exposed);

    vector<int> still_infected;
    vector<int> newly_recovered;
    for (int u : current_infected) {
        graph.nodes[u].time_infected++;
        const int infection_target = disease_timers[u].infectious_target > 0
                                           ? disease_timers[u].infectious_target
                                           : params.infection_time;
        if (graph.nodes[u].time_infected >= infection_target) {
            node_states[u] = R_SEIRS;
            graph.nodes[u].state = RECOVERED;
            graph.nodes[u].time_infected = 0;
            graph.nodes[u].infectiousness = 0.0f;
            sampleTimersForNode(u, R_SEIRS);
            newly_recovered.push_back(u);
        } else {
            still_infected.push_back(u);
        }
    }

    infected_nodes = still_infected;
    infected_nodes.insert(infected_nodes.end(), newly_infected.begin(), newly_infected.end());

    vector<int> current_recovered = recovered_nodes;
    vector<int> still_recovered;
    for (int u : current_recovered) {
        graph.nodes[u].time_infected++;
        const int immunity_target = disease_timers[u].immunity_target > 0
                                            ? disease_timers[u].immunity_target
                                            : params.immunity_time;
        if (graph.nodes[u].time_infected >= immunity_target) {
            node_states[u] = S_SEIRS;
            graph.nodes[u].state = SUSCEPTIBLE;
            graph.nodes[u].time_infected = 0;
        } else {
            still_recovered.push_back(u);
        }
    }
    recovered_nodes.swap(still_recovered);
    recovered_nodes.insert(recovered_nodes.end(), newly_recovered.begin(), newly_recovered.end());

    debugValidateState();
}

bool SEIRSSimulation::finished() const {
    return infected_nodes.empty() && exposed_nodes.empty();
}

const Graph3D& SEIRSSimulation::getGraph() const {
    return graph;
}

SEIRSCompartmentCounts SEIRSSimulation::getCompartmentCounts() const {
    SEIRSCompartmentCounts counts;
    const int n = static_cast<int>(node_states.size());
    for (int i = 0; i < n; ++i) {
        switch (node_states[i]) {
            case S_SEIRS:
                ++counts.susceptible;
                break;
            case E_SEIRS:
                ++counts.exposed;
                break;
            case I_SEIRS:
                ++counts.infectious;
                break;
            case R_SEIRS:
                ++counts.recovered;
                break;
        }
    }
    return counts;
}

void SEIRSSimulation::sampleTimersForNode(int node_id, NodeSEIRSState next_state) {
    if (node_id < 0 || node_id >= static_cast<int>(disease_timers.size())) {
        return;
    }
    switch (next_state) {
        case E_SEIRS:
            disease_timers[node_id].incubation_target = sampleIncubationDuration(node_id);
            break;
        case I_SEIRS:
            disease_timers[node_id].infectious_target = sampleInfectiousDuration(node_id);
            break;
        case R_SEIRS:
            disease_timers[node_id].immunity_target = sampleImmunityDuration(node_id);
            break;
        default:
            break;
    }
}

int SEIRSSimulation::sampleIncubationDuration(int node_id) const {
    const float mean = 5.0f;
    const float sd = 2.0f;
    const float sigma = std::sqrt(std::log(1.0f + (sd * sd) / (mean * mean)));
    const float mu = std::log(mean) - 0.5f * sigma * sigma;
    const float base = std::max(1.0f, sampleLogNormal(mu, sigma));
    const float adjusted = base / std::max(0.3f, graph.nodes[node_id].susceptibility_factor);
    return clampDuration(adjusted, 1, 14);
}

int SEIRSSimulation::sampleInfectiousDuration(int node_id) const {
    const float shape = 2.0f;
    const float scale = 3.5f; // mean 7 days
    const float base = std::max(1.0f, sampleGamma(shape, scale));
    const float adjusted = base * std::max(0.3f, graph.nodes[node_id].recovery_factor);
    return clampDuration(adjusted, 2, 21);
}

int SEIRSSimulation::sampleImmunityDuration(int node_id) const {
    const float shape = 25.0f;
    const float scale = 12.0f; // mean 300 days, sd ≈ 60
    const float base = std::max(1.0f, sampleGamma(shape, scale));
    const float adjusted = base / std::max(0.3f, graph.nodes[node_id].recovery_factor);
    return clampDuration(adjusted, 240, 540);
}

void SEIRSSimulation::degradeInfectiousness() {
    for (auto& node : graph.nodes) {
        if (node.state == INFECTED) {
            node.infectiousness = std::min(1.0f, node.infectiousness * 0.7f + 0.3f * node.contact_factor);
        } else {
            node.infectiousness *= 0.85f;
            if (node.infectiousness < 0.01f) {
                node.infectiousness = 0.0f;
            }
        }
    }
}

float SEIRSSimulation::infectionProbability(int infector, int target) const {
    const float base_prob = params.infection_prob;
    const float weight = graph.getEdgeWeight(infector, target);
    const float contact = graph.nodes[infector].contact_factor;
    const float susceptibility = graph.nodes[target].susceptibility_factor;
    const float brightness_boost = 0.5f + graph.nodes[infector].infectiousness;
    const float superspreader = graph.nodes[infector].superspreader_factor;
    const float raw = base_prob * weight * contact * susceptibility * brightness_boost * superspreader;
    return std::clamp(raw, 0.0f, 1.0f);
}

void SEIRSSimulation::performNetworkMaintenance() {
    rewireFraction(adaptation_settings.rewire_fraction);
    mutateEdges(adaptation_settings.mutation_edges);
}

void SEIRSSimulation::rewireFraction(float fraction) {
    const int total_edges = static_cast<int>(graph.edges.size());
    if (total_edges == 0 || fraction <= 0.0f) {
        return;
    }
    const int desired = std::max(1, static_cast<int>(std::round(total_edges * fraction)));
    vector<Edge> snapshot = graph.edges;
    shuffle(snapshot.begin(), snapshot.end(), globalRng());
    const int node_count = static_cast<int>(graph.nodes.size());

    for (int i = 0; i < desired && i < static_cast<int>(snapshot.size()); ++i) {
        const Edge edge = snapshot[i];
        if (!graph.hasEdge(edge.u, edge.v)) {
            continue;
        }
        graph.removeEdge(edge.u, edge.v);

        int attempts = 0;
        while (attempts < node_count * 2 && node_count > 1) {
            const int candidate = uniformInt(0, node_count - 1);
            if (candidate != edge.u && !graph.hasEdge(edge.u, candidate)) {
                graph.addEdge(edge.u, candidate);
                break;
            }
            ++attempts;
        }
    }
}

void SEIRSSimulation::mutateEdges(int addCount) {
    if (addCount <= 0 || graph.nodes.empty()) {
        return;
    }

    vector<Edge> current_edges = graph.edges;
    shuffle(current_edges.begin(), current_edges.end(), globalRng());
    const int removals = std::min(addCount, static_cast<int>(current_edges.size()));
    for (int i = 0; i < removals; ++i) {
        graph.removeEdge(current_edges[i].u, current_edges[i].v);
    }

    const int node_count = static_cast<int>(graph.nodes.size());
    int added = 0;
    int attempts = 0;
    const int max_attempts = addCount * 20;
    while (added < addCount && attempts < max_attempts) {
        const int u = uniformInt(0, node_count - 1);
        const int v = uniformInt(0, node_count - 1);
        if (u != v && !graph.hasEdge(u, v)) {
            graph.addEdge(u, v);
            ++added;
        }
        ++attempts;
    }
}

void SEIRSSimulation::createGatheringCluster() {
    temporary_edges.clear();
    const int node_count = static_cast<int>(graph.nodes.size());
    const int cluster_size = std::min(adaptation_settings.gathering_size, node_count);
    if (cluster_size < 2) {
        return;
    }
    if (adaptation_settings.gathering_connection_probability <= 0.0f) {
        return;
    }

    vector<int> indices(node_count);
    for (int i = 0; i < node_count; ++i) {
        indices[i] = i;
    }
    shuffle(indices.begin(), indices.end(), globalRng());
    indices.resize(cluster_size);

    vector<int> attendees = indices;
    for (int i = 0; i < cluster_size; ++i) {
        for (int j = i + 1; j < cluster_size; ++j) {
            const int u = indices[i];
            const int v = indices[j];
            if (!graph.hasEdge(u, v) && chance(adaptation_settings.gathering_connection_probability)) {
                graph.addEdge(u, v);
                Edge e{u, v, graph.getEdgeWeight(u, v)};
                temporary_edges.push_back(e);
            }
        }
    }

    if (adaptation_settings.gathering_infection_probability > 0.0f) {
        for (int node_id : attendees) {
            if (node_states[node_id] == S_SEIRS && chance(adaptation_settings.gathering_infection_probability)) {
                node_states[node_id] = E_SEIRS;
                graph.nodes[node_id].state = SUSCEPTIBLE;
                graph.nodes[node_id].time_infected = 0;
                sampleTimersForNode(node_id, E_SEIRS);
                exposed_nodes.push_back(node_id);
            }
        }
    }
}

void SEIRSSimulation::dismantleGatheringCluster() {
    if (temporary_edges.empty()) {
        return;
    }
    for (const auto& edge : temporary_edges) {
        graph.removeEdge(edge.u, edge.v);
    }
    temporary_edges.clear();
}

void SEIRSSimulation::reseedInfections(int count) {
    if (count <= 0) {
        return;
    }
    vector<int> susceptibles;
    susceptibles.reserve(graph.nodes.size());
    for (size_t i = 0; i < node_states.size(); ++i) {
        if (node_states[i] == S_SEIRS) {
            susceptibles.push_back(static_cast<int>(i));
        }
    }
    if (susceptibles.empty()) {
        return;
    }
    shuffle(susceptibles.begin(), susceptibles.end(), globalRng());
    const int to_infect = std::min(count, static_cast<int>(susceptibles.size()));
    for (int i = 0; i < to_infect; ++i) {
        const int node_id = susceptibles[i];
        node_states[node_id] = I_SEIRS;
        graph.nodes[node_id].state = INFECTED;
        graph.nodes[node_id].time_infected = 0;
        graph.nodes[node_id].infectiousness = std::min(1.0f, 0.7f * graph.nodes[node_id].contact_factor);
        sampleTimersForNode(node_id, I_SEIRS);
        infected_nodes.push_back(node_id);
    }
}

void SEIRSSimulation::debugValidateState() const {
#ifndef NDEBUG
    const int node_count = static_cast<int>(graph.nodes.size());
    assert(static_cast<int>(node_states.size()) == node_count);

    vector<char> membership(node_states.size(), 0);
    auto mark = [&](const vector<int>& indices, NodeSEIRSState expected) {
        for (int idx : indices) {
            assert(idx >= 0 && idx < node_count);
            assert(node_states[idx] == expected);
            assert(membership[idx] == 0);
            membership[idx] = 1;
        }
    };

    mark(exposed_nodes, E_SEIRS);
    mark(infected_nodes, I_SEIRS);
    mark(recovered_nodes, R_SEIRS);

    for (int i = 0; i < node_count; ++i) {
        switch (node_states[i]) {
            case S_SEIRS:
                assert(graph.nodes[i].state == SUSCEPTIBLE);
                break;
            case E_SEIRS:
                assert(graph.nodes[i].state == SUSCEPTIBLE);
                break;
            case I_SEIRS:
                assert(graph.nodes[i].state == INFECTED);
                break;
            case R_SEIRS:
                assert(graph.nodes[i].state == RECOVERED);
                break;
        }
    }

    for (int i = 0; i < node_count; ++i) {
        if (membership[i] == 0) {
            assert(node_states[i] == S_SEIRS);
        }
    }
#endif
}
