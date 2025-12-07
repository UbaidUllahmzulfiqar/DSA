#include "Epidemiology.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <sstream>

#include "../core/Graph3d.hpp"
#include "../ui/SimulationApp.hpp"

namespace epi {

float computeMeanDegree(const Graph3D& graph) {
    if (graph.nodes.empty()) {
        return 0.0f;
    }
    long long degree_sum = 0;
    for (const auto& neighbors : graph.adj) {
        degree_sum += static_cast<long long>(neighbors.size());
    }
    return static_cast<float>(degree_sum) / static_cast<float>(graph.nodes.size());
}

float computeEarlyGrowthRate(const std::vector<int>& infectiousHistory, int window) {
    if (infectiousHistory.empty()) {
        return 0.0f;
    }

    size_t start = 0;
    while (start < infectiousHistory.size() && infectiousHistory[start] < 5) {
        ++start;
    }
    if (start >= infectiousHistory.size()) {
        return 0.0f;
    }

    const size_t end = std::min(infectiousHistory.size(), start + static_cast<size_t>(window));
    if (end - start < 2) {
        return 0.0f;
    }

    std::vector<double> xs;
    std::vector<double> ys;
    xs.reserve(end - start);
    ys.reserve(end - start);

    for (size_t t = start; t < end; ++t) {
        xs.push_back(static_cast<double>(t - start));
        ys.push_back(std::log(static_cast<double>(infectiousHistory[t]) + 1.0));
    }

    const double n = static_cast<double>(xs.size());
    const double sum_x = std::accumulate(xs.begin(), xs.end(), 0.0);
    const double sum_y = std::accumulate(ys.begin(), ys.end(), 0.0);
    double sum_xy = 0.0;
    double sum_xx = 0.0;
    for (size_t i = 0; i < xs.size(); ++i) {
        sum_xy += xs[i] * ys[i];
        sum_xx += xs[i] * xs[i];
    }

    const double denominator = n * sum_xx - sum_x * sum_x;
    if (denominator == 0.0) {
        return 0.0f;
    }
    const double slope = (n * sum_xy - sum_x * sum_y) / denominator;
    return static_cast<float>(slope);
}

int countWaves(const std::vector<int>& infectiousHistory, int minPeakSize) {
    if (infectiousHistory.size() < 3) {
        return 0;
    }
    minPeakSize = std::max(1, minPeakSize);
    int peaks = 0;
    for (size_t i = 1; i + 1 < infectiousHistory.size(); ++i) {
        const int prev = infectiousHistory[i - 1];
        const int curr = infectiousHistory[i];
        const int next = infectiousHistory[i + 1];
        if (curr >= minPeakSize && curr > prev && curr >= next) {
            ++peaks;
        }
    }
    return peaks;
}

EpidemiologicalSummary buildEpidemiologicalSummary(const SimulationTelemetry& telemetry,
                                                   const Graph3D* graph,
                                                   const SimulationParameterSet& params) {
    EpidemiologicalSummary summary;
    summary.population = graph ? static_cast<int>(graph->nodes.size()) : params.population;
    summary.meanDegree = (graph != nullptr) ? computeMeanDegree(*graph) : 0.0f;
    summary.structuralR0 = params.infectionProbability * summary.meanDegree * static_cast<float>(params.infectionDuration);
    summary.stepsCompleted = telemetry.lastTimestep;
    summary.peakInfectious = telemetry.peakInfectious;
    summary.peakTimestep = telemetry.peakTimestep;
    summary.peakFraction = (summary.population > 0)
                               ? static_cast<float>(summary.peakInfectious) / static_cast<float>(summary.population)
                               : 0.0f;
    summary.finalCounts = telemetry.compartmentHistory.empty()
                              ? SEIRSCompartmentCounts{}
                              : telemetry.compartmentHistory.back();
    summary.attackRate = (summary.population > 0)
                             ? 1.0f - (static_cast<float>(summary.finalCounts.susceptible) /
                                       static_cast<float>(summary.population))
                             : 0.0f;
    summary.growthRate = computeEarlyGrowthRate(telemetry.infectiousHistory);
    summary.growthR0 = (summary.growthRate > 0.0f)
                           ? 1.0f + summary.growthRate * static_cast<float>(params.infectionDuration)
                           : 0.0f;
    summary.waveThreshold = std::max(5, summary.population / 50);
    summary.waveCount = countWaves(telemetry.infectiousHistory, summary.waveThreshold);
    return summary;
}

std::string formatEpidemiologicalSummary(const EpidemiologicalSummary& summary) {
    std::ostringstream oss;
    oss << "=== Epidemiological Summary ===\n";
    oss << "Mean degree: " << summary.meanDegree << "\n";
    oss << "Peak infectious count: " << summary.peakInfectious << " (" << summary.peakFraction * 100.0f
        << "% of population) at t=" << summary.peakTimestep << "\n";
    oss << "Epidemic duration (steps): " << summary.stepsCompleted << "\n";
    oss << "Final attack rate: " << summary.attackRate * 100.0f << "%\n";
    oss << "Final counts S/E/I/R: " << summary.finalCounts.susceptible << "/" << summary.finalCounts.exposed
        << "/" << summary.finalCounts.infectious << "/" << summary.finalCounts.recovered << "\n";
    oss << "Structural R0 estimate: " << summary.structuralR0 << "\n";
    oss << "Growth-based R0 estimate: " << summary.growthR0 << " (growth rate " << summary.growthRate << ")\n";
    oss << "Wave count (threshold " << summary.waveThreshold << "): " << summary.waveCount << "\n";
    return oss.str();
}

} // namespace epi
