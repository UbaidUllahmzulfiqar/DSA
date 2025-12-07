#pragma once
#include <vector>

using std::vector;

enum NodeState { SUSCEPTIBLE, INFECTED, RECOVERED };

struct Node {
	float x;
	float y;
	NodeState state;
};

class Graph {
public:
	Graph(int n);
	void addEdge(int u, int v);
	const vector<int>& getNeighbors(int u) const;
	int numNodes() const { return static_cast<int>(nodes.size()); }
	vector<Node> nodes;
private:
	vector<vector<int>> adj;
};
