#pragma once

#include <string>
#include <vector>

#include "../simulation/SEIRS.hpp"

class Graph3D;
struct SimulationTelemetry;
struct SimulationParameterSet;

namespace epi {

struct EpidemiologicalSummary {
    int population = 0;
    float meanDegree = 0.0f;
    int peakInfectious = 0;
    float peakFraction = 0.0f;
    int peakTimestep = 0;
    int stepsCompleted = 0;
    float attackRate = 0.0f;
    SEIRSCompartmentCounts finalCounts{};
    float structuralR0 = 0.0f;
    float growthRate = 0.0f;
    float growthR0 = 0.0f;
    int waveThreshold = 0;
    int waveCount = 0;
};

float computeMeanDegree(const Graph3D& graph);
float computeEarlyGrowthRate(const std::vector<int>& infectiousHistory, int window = 10);
int countWaves(const std::vector<int>& infectiousHistory, int minPeakSize);
EpidemiologicalSummary buildEpidemiologicalSummary(const SimulationTelemetry& telemetry,
                                                   const Graph3D* graph,
                                                   const SimulationParameterSet& params);
std::string formatEpidemiologicalSummary(const EpidemiologicalSummary& summary);

} // namespace epi
