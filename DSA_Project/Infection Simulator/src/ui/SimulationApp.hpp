#pragma once

#include <SFML/Graphics.hpp>
#include <functional>
#include <memory>
#include <vector>

#include "../core/Graph3d.hpp"
#include "../simulation/SEIRS.hpp"

struct SimulationTelemetry {
    std::vector<SEIRSCompartmentCounts> compartmentHistory;
    std::vector<int> infectiousHistory;
    int peakInfectious = 0;
    int peakTimestep = 0;
    int lastTimestep = 0;

    void record(int timestep, const SEIRSCompartmentCounts& counts) {
        lastTimestep = timestep;
        if (static_cast<int>(compartmentHistory.size()) > timestep) {
            compartmentHistory[timestep] = counts;
            infectiousHistory[timestep] = counts.infectious;
        } else {
            compartmentHistory.push_back(counts);
            infectiousHistory.push_back(counts.infectious);
        }
        if (counts.infectious > peakInfectious) {
            peakInfectious = counts.infectious;
            peakTimestep = timestep;
        }
    }
};

struct SimulationAppOptions {
    int maxTimesteps = 1000;
    float stepIntervalSeconds = 0.15f;
    bool autoCloseOnCompletion = false;
    bool forceFullDuration = false;
};

struct SimulationParameterSet {
    int population = 1000;
    int initialInfected = 5;
    float infectionProbability = 0.30f;
    int incubationPeriod = 5;
    int infectionDuration = 7;
    int immunityDuration = 120;
    int reseedInterval = 45;
    int reseedCount = 10;
};

struct ScenarioPreset {
    std::string name;
    std::string subtitle;
    SimulationParameterSet params;
};

struct SimulationBuilderResult {
    std::unique_ptr<Graph3D> graph;
    std::unique_ptr<SEIRSSimulation> simulation;
};

using SimulationBuilder = std::function<SimulationBuilderResult(const SimulationParameterSet& params)>;

class SimulationApp {
public:
    SimulationApp(SimulationBuilder builder,
                  const SimulationParameterSet& initialParams,
                  SimulationAppOptions options = {});

    void setStepCallback(std::function<void(int, const SEIRSCompartmentCounts&)> callback);

    void run();

    const SimulationTelemetry& telemetry() const { return m_telemetry; }
    const Graph3D* currentGraph() const { return m_graph.get(); }
    const SimulationParameterSet& currentParams() const { return m_currentParams; }
    int stepsCompleted() const { return m_stepsCompleted; }
    bool reachedEnd() const { return m_reachedEnd; }

private:
    struct SliderControl {
        std::string label;
        std::string units;
        float minValue = 0.0f;
        float maxValue = 1.0f;
        bool integer = false;
        std::function<float()> getter;
        std::function<void(float)> setter;
        std::function<float()> minProvider;
        std::function<float()> maxProvider;
        float cachedMin = 0.0f;
        float cachedMax = 1.0f;
        sf::FloatRect trackBounds{};
    };

    struct Theme {
        sf::Color sceneBackground;
        sf::Color panelTop;
        sf::Color panelBottom;
        sf::Color panelOutline;
        sf::Color textPrimary;
        sf::Color textMuted;
        sf::Color buttonPrimary;
        sf::Color buttonAccent;
        sf::Color chartFill;
        sf::Color chartLine;
    };

    SimulationBuilder m_builder;
    std::unique_ptr<Graph3D> m_graph;
    std::unique_ptr<SEIRSSimulation> m_simulation;
    SimulationTelemetry m_telemetry;
    SimulationAppOptions m_options;
    std::function<void(int, const SEIRSCompartmentCounts&)> m_stepCallback;

    SimulationParameterSet m_currentParams;
    SimulationParameterSet m_pendingParams;
    SimulationParameterSet m_defaultParams;
    std::vector<ScenarioPreset> m_presets;

    sf::RenderWindow m_window;
    sf::Font m_font;
    sf::Text m_overlayText;
    sf::Text m_summaryText;

    bool m_paused = false;
    bool m_singleStepRequested = false;
    bool m_draggingRotate = false;
    bool m_draggingPan = false;
    bool m_mouseDownOnCanvas = false;
    sf::Vector2i m_lastMousePos{0, 0};
    float m_leftDragDistanceSquared = 0.0f;
    float m_cameraYaw = 0.3f;
    float m_cameraPitch = 0.5f;
    float m_cameraZoom = 420.0f;
    sf::Vector2f m_cameraPan{0.0f, 0.0f};
    float m_cameraYawTarget = 0.3f;
    float m_cameraPitchTarget = 0.5f;
    float m_cameraZoomTarget = 420.0f;
    sf::Vector2f m_cameraPanTarget{0.0f, 0.0f};

    sf::Clock m_stepClock;
    sf::Clock m_visualClock;
    sf::Clock m_cameraClock;
    int m_stepsCompleted = 0;
    bool m_reachedEnd = false;
    bool m_uiCaptureMouse = false;
    int m_selectedNode = -1;
    std::vector<char> m_neighborHighlight;
    std::vector<sf::Color> m_nodeColorCache;

    sf::FloatRect m_pauseButtonBounds{};
    sf::FloatRect m_applyButtonBounds{};
    sf::FloatRect m_defaultsButtonBounds{};
    std::vector<sf::FloatRect> m_presetButtonBounds;
    sf::FloatRect m_controlPanelBounds{};
    std::vector<SliderControl> m_sliders;
    int m_activeSlider = -1;
    bool m_sliderDragging = false;
    std::vector<Theme> m_themes;
    size_t m_themeIndex = 0;
    Theme m_activeTheme{};

    void processEvents();
    void handleEvent(const sf::Event& event);
    void handleKeyPressed(sf::Keyboard::Key key);
    void updateSimulation();
    void draw();
    void drawEdges(sf::RenderTarget& target);
    void drawNodes(sf::RenderTarget& target);
    void drawControlPanel(sf::RenderTarget& target);
    void drawButton(sf::RenderTarget& target, const sf::FloatRect& bounds, const std::string& label, bool accent) const;
    void drawSlider(sf::RenderTarget& target,
                    SliderControl& slider,
                    const sf::FloatRect& rowBounds,
                    bool alternate);
    void drawInfectionTrend(sf::RenderTarget& target);
    void handleUiClick(const sf::Vector2i& position);
    void handleSceneClick(const sf::Vector2i& position);
    void updateOverlay();
    void refreshSummaryText();
    bool ensureFontLoaded();
    void buildSliderControls();
    void initializeThemes();
    void initializePresets();
    void applyTheme(size_t index);
    void cycleTheme();
    void restoreDefaultParameters();
    void applyPreset(size_t index);
    int presetButtonIndexAtPosition(const sf::Vector2f& pos) const;
    int sliderIndexAtPosition(const sf::Vector2f& pos) const;
    void beginSliderDrag(int sliderIndex, float mouseX);
    void updateSliderFromMouse(int sliderIndex, float mouseX);
    void endSliderDrag();
    sf::Color computeNodeColor(const Node& node, float pulse) const;
    sf::Color lerpColor(const sf::Color& a, const sf::Color& b, float t) const;
    void rebuildSimulation(const SimulationParameterSet& params, bool initial = false);
    void updateSelection(int nodeIndex);
    void clearSelection();
    void focusCameraOnNode(int nodeIndex);
    void updateCameraSmoothing();
    int pickNodeAtPosition(const sf::Vector2f& position) const;

    sf::Vector2f projectPoint(const Node& node, float& depth) const;
};
