#pragma once
#include <vector>
#include "Graph3d.hpp"

class WSNetwork {
public:
    static Graph3D generate(int n, int k, float beta);
};
