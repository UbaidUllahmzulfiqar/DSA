#pragma once

#include <random>

using std::gamma_distribution;
using std::lognormal_distribution;
using std::mt19937;
using std::random_device;
using std::uniform_int_distribution;
using std::uniform_real_distribution;

inline mt19937& globalRng() {
    static mt19937 rng(random_device{}());
    return rng;
}

inline void reseedRng(unsigned int seed) {
    globalRng().seed(seed);
}

inline float uniformFloat(float a, float b) {
    uniform_real_distribution<float> dist(a, b);
    return dist(globalRng());
}

inline int uniformInt(int a, int b) {
    uniform_int_distribution<int> dist(a, b);
    return dist(globalRng());
}

inline bool chance(float probability) {
    if (probability <= 0.0f) {
        return false;
    }
    if (probability >= 1.0f) {
        return true;
    }
    return uniformFloat(0.0f, 1.0f) < probability;
}

inline float sampleLogNormal(float mean, float stddev) {
    lognormal_distribution<float> dist(mean, stddev);
    return dist(globalRng());
}

inline float sampleGamma(float shape, float scale) {
    gamma_distribution<float> dist(shape, scale);
    return dist(globalRng());
}
