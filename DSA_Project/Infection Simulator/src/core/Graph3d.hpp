#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "../utils/Random.hpp"

using std::find;
using std::vector;

enum NodeState { SUSCEPTIBLE, INFECTED, RECOVERED };

enum AgeGroup { CHILD, ADULT, ELDERLY };

struct VisualDescriptor {
    NodeState state;
    float size;
    float brightness;
};

struct Node {
    int id;
    float x;
    float y;
    float z;
    NodeState state;
    int time_infected;
    AgeGroup age_group;
    float susceptibility_factor;
    float contact_factor;
    float recovery_factor;
    float infectiousness;
    float superspreader_factor;
    int household_id;
};

struct Edge {
    int u;
    int v;
    float weight;
};

class Graph3D {
public:
    explicit Graph3D(int n = 0) {
        nodes.reserve(n);
        adj.reserve(n);
        adjWeights.reserve(n);
        for (int i = 0; i < n; ++i) {
            addNode();
        }
    }

    void addNode() {
        Node node;
        node.id = static_cast<int>(nodes.size());
        node.x = uniformFloat(-1.0f, 1.0f);
        node.y = uniformFloat(-1.0f, 1.0f);
        node.z = uniformFloat(-1.0f, 1.0f);
        node.state = SUSCEPTIBLE;
        node.time_infected = 0;
        assignDemographics(node);
        node.household_id = -1;
        nodes.push_back(node);
        adj.emplace_back();
        adjWeights.emplace_back();
    }

    void addEdge(int u, int v, float weight = -1.0f) {
        if (!isValidIndex(u) || !isValidIndex(v) || u == v) {
            return;
        }
        if (hasEdge(u, v)) {
            return;
        }
        const float w = (weight <= 0.0f) ? randomTransmissionWeight() : weight;
        adj[u].push_back(v);
        adjWeights[u].push_back(w);
        adj[v].push_back(u);
        adjWeights[v].push_back(w);
        edges.push_back({u, v, w});
    }

    bool hasEdge(int u, int v) const {
        if (!isValidIndex(u) || !isValidIndex(v)) {
            return false;
        }
        const vector<int>& neighbors = adj[u];
        return find(neighbors.begin(), neighbors.end(), v) != neighbors.end();
    }

    void removeEdge(int u, int v) {
        if (!isValidIndex(u) || !isValidIndex(v) || !hasEdge(u, v)) {
            return;
        }
        removeNeighbor(u, v);
        removeNeighbor(v, u);
        for (auto it = edges.begin(); it != edges.end(); ++it) {
            if ((it->u == u && it->v == v) || (it->u == v && it->v == u)) {
                edges.erase(it);
                break;
            }
        }
    }

    float getEdgeWeight(int u, int v) const {
        if (!isValidIndex(u) || !isValidIndex(v)) {
            return 0.0f;
        }
        const vector<int>& neighbors = adj[u];
        const vector<float>& weights = adjWeights[u];
        for (size_t i = 0; i < neighbors.size(); ++i) {
            if (neighbors[i] == v) {
                return weights[i];
            }
        }
        return 0.0f;
    }

    void setEdgeWeight(int u, int v, float newWeight) {
        if (!isValidIndex(u) || !isValidIndex(v)) {
            return;
        }
        updateNeighborWeight(u, v, newWeight);
        updateNeighborWeight(v, u, newWeight);
        for (auto& edge : edges) {
            if ((edge.u == u && edge.v == v) || (edge.u == v && edge.v == u)) {
                edge.weight = newWeight;
                break;
            }
        }
    }

    int degree(int idx) const {
        if (!isValidIndex(idx)) {
            return 0;
        }
        return static_cast<int>(adj[idx].size());
    }

    VisualDescriptor describeNodeVisual(int idx) const {
        VisualDescriptor descriptor{};
        if (!isValidIndex(idx)) {
            descriptor.state = SUSCEPTIBLE;
            descriptor.size = 0.0f;
            descriptor.brightness = 0.0f;
            return descriptor;
        }
        descriptor.state = nodes[idx].state;
        descriptor.size = 1.0f + static_cast<float>(degree(idx));
        descriptor.brightness = nodes[idx].infectiousness;
        return descriptor;
    }

    vector<Node> nodes;
    vector<Edge> edges;
    vector<vector<int>> adj;
    vector<vector<float>> adjWeights;

private:
    bool isValidIndex(int idx) const {
        return idx >= 0 && idx < static_cast<int>(nodes.size());
    }

    void assignDemographics(Node& node) {
        const float roll = uniformFloat(0.0f, 1.0f);
        if (roll < 0.25f) {
            node.age_group = CHILD;
            node.contact_factor = 1.2f;
            node.susceptibility_factor = 0.8f;
            node.recovery_factor = 0.9f;
        } else if (roll < 0.8f) {
            node.age_group = ADULT;
            node.contact_factor = 1.0f;
            node.susceptibility_factor = 1.0f;
            node.recovery_factor = 1.0f;
        } else {
            node.age_group = ELDERLY;
            node.contact_factor = 0.8f;
            node.susceptibility_factor = 1.3f;
            node.recovery_factor = 1.3f;
        }
        node.infectiousness = 0.0f;
        const float superspreader_shape = 0.3f;
        const float superspreader_scale = 1.0f / superspreader_shape;
        node.superspreader_factor = std::max(0.1f, sampleGamma(superspreader_shape, superspreader_scale));
    }

    static float randomTransmissionWeight() {
        return uniformFloat(0.1f, 0.6f);
    }

    void removeNeighbor(int u, int v) {
        vector<int>& neighbors = adj[u];
        vector<float>& weights = adjWeights[u];
        for (size_t i = 0; i < neighbors.size(); ++i) {
            if (neighbors[i] == v) {
                const auto idx = static_cast<vector<int>::difference_type>(i);
                neighbors.erase(neighbors.begin() + idx);
                weights.erase(weights.begin() + idx);
                return;
            }
        }
    }

    void updateNeighborWeight(int u, int v, float newWeight) {
        vector<int>& neighbors = adj[u];
        vector<float>& weights = adjWeights[u];
        for (size_t i = 0; i < neighbors.size(); ++i) {
            if (neighbors[i] == v) {
                weights[i] = newWeight;
                return;
            }
        }
    }
};
