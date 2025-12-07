#include "Graph.hpp"
#include "../utils/Random.hpp"

Graph::Graph(int n) {
	nodes.resize(n);
	adj.resize(n);

	for (int i = 0; i < n; ++i) {
		nodes[i].x = uniformFloat(50.0f, 550.0f);
		nodes[i].y = uniformFloat(50.0f, 550.0f);
		nodes[i].state = SUSCEPTIBLE;
	}
}

void Graph::addEdge(int u, int v) {
	adj[u].push_back(v);
	adj[v].push_back(u);
}

const vector<int>& Graph::getNeighbors(int u) const {
	return adj[u];
}
