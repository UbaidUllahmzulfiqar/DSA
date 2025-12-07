#include "SimulationApp.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "../utils/Epidemiology.hpp"

namespace {
constexpr float kMinZoom = 120.0f;
constexpr float kMaxZoom = 1800.0f;
constexpr float kRotateSensitivity = 0.004f;
constexpr float kPanSensitivity = 1.0f;
constexpr float kClickThresholdSquared = 36.0f;  // ~6px drag allowance

sf::FloatRect makeRect(float left, float top, float width, float height) {
    return sf::FloatRect(sf::Vector2f(left, top), sf::Vector2f(width, height));
}
}

SimulationApp::SimulationApp(SimulationBuilder builder,
                                                         const SimulationParameterSet& initialParams,
                                                         SimulationAppOptions options)
        : m_builder(std::move(builder)),
            m_options(options),
            m_currentParams(initialParams),
            m_pendingParams(initialParams),
            m_defaultParams(initialParams),
    m_window(sf::VideoMode(sf::Vector2u(1280u, 800u)), "Infection Simulator", sf::Style::Default),
    m_overlayText(m_font, "", 16u),
    m_summaryText(m_font, "", 15u) {
    m_window.setVerticalSyncEnabled(true);
    ensureFontLoaded();
    m_overlayText.setCharacterSize(16);
    m_overlayText.setFillColor(sf::Color::White);
    m_overlayText.setOutlineColor(sf::Color(0, 0, 0, 180));
    m_overlayText.setOutlineThickness(2.0f);
    m_summaryText.setCharacterSize(15);
    m_summaryText.setFillColor(sf::Color(255, 235, 210));
    m_summaryText.setOutlineColor(sf::Color(0, 0, 0, 180));
    m_summaryText.setOutlineThickness(2.0f);
    m_cameraYawTarget = m_cameraYaw;
    m_cameraPitchTarget = m_cameraPitch;
    m_cameraZoomTarget = m_cameraZoom;
    m_cameraPanTarget = m_cameraPan;
    initializeThemes();
    initializePresets();
    buildSliderControls();
    rebuildSimulation(initialParams, true);
}

void SimulationApp::setStepCallback(std::function<void(int, const SEIRSCompartmentCounts&)> callback) {
    m_stepCallback = std::move(callback);
}

void SimulationApp::run() {
    while (m_window.isOpen()) {
        processEvents();
        updateSimulation();
        draw();
        if (m_reachedEnd && m_options.autoCloseOnCompletion) {
            m_window.close();
        }
    }
}

void SimulationApp::processEvents() {
    while (auto eventOpt = m_window.pollEvent()) {
        handleEvent(*eventOpt);
    }
}

void SimulationApp::handleEvent(const sf::Event& event) {
    if (event.is<sf::Event::Closed>()) {
        m_window.close();
        return;
    }

    if (const auto* resized = event.getIf<sf::Event::Resized>()) {
        sf::View view(sf::FloatRect(sf::Vector2f(0.0f, 0.0f),
                                    sf::Vector2f(static_cast<float>(resized->size.x),
                                                 static_cast<float>(resized->size.y))));
        m_window.setView(view);
        return;
    }

    if (const auto* keyPressed = event.getIf<sf::Event::KeyPressed>()) {
        handleKeyPressed(keyPressed->code);
        return;
    }

    if (const auto* wheel = event.getIf<sf::Event::MouseWheelScrolled>()) {
        if (wheel->wheel == sf::Mouse::Wheel::Vertical) {
            const float delta = wheel->delta;
            m_cameraZoomTarget = std::clamp(m_cameraZoomTarget * (1.0f + delta * 0.1f), kMinZoom, kMaxZoom);
        }
        return;
    }

    if (const auto* mousePressed = event.getIf<sf::Event::MouseButtonPressed>()) {
        const sf::Vector2f mousePos(static_cast<float>(mousePressed->position.x),
                                    static_cast<float>(mousePressed->position.y));
        const int sliderIdx = sliderIndexAtPosition(mousePos);
        const bool sliderHit = sliderIdx >= 0;
        const bool scenarioHit = (presetButtonIndexAtPosition(mousePos) >= 0);
        const bool buttonHit = m_pauseButtonBounds.contains(mousePos) ||
                       m_applyButtonBounds.contains(mousePos) ||
                       m_defaultsButtonBounds.contains(mousePos) ||
                       scenarioHit;
        const bool uiHit = buttonHit || sliderHit || m_controlPanelBounds.contains(mousePos);
        m_lastMousePos = mousePressed->position;
        m_uiCaptureMouse = uiHit;
        m_mouseDownOnCanvas = !uiHit && (mousePressed->button == sf::Mouse::Button::Left);
        if (m_mouseDownOnCanvas) {
            m_leftDragDistanceSquared = 0.0f;
        }
        if (sliderHit && mousePressed->button == sf::Mouse::Button::Left) {
            beginSliderDrag(sliderIdx, mousePos.x);
        } else if (!uiHit) {
            if (mousePressed->button == sf::Mouse::Button::Left) {
                m_draggingRotate = true;
            } else if (mousePressed->button == sf::Mouse::Button::Right) {
                m_draggingPan = true;
            }
        }
        return;
    }

    if (const auto* mouseReleased = event.getIf<sf::Event::MouseButtonReleased>()) {
        if (mouseReleased->button == sf::Mouse::Button::Left) {
            if (m_sliderDragging) {
                endSliderDrag();
            } else if (m_uiCaptureMouse) {
                handleUiClick(mouseReleased->position);
            }
            if (!m_uiCaptureMouse && m_mouseDownOnCanvas &&
                m_leftDragDistanceSquared <= kClickThresholdSquared) {
                handleSceneClick(mouseReleased->position);
            }
            m_draggingRotate = false;
            m_uiCaptureMouse = false;
            m_mouseDownOnCanvas = false;
        } else if (mouseReleased->button == sf::Mouse::Button::Right) {
            if (!m_uiCaptureMouse) {
                m_draggingPan = false;
            }
        }
        return;
    }

    if (const auto* mouseMoved = event.getIf<sf::Event::MouseMoved>()) {
        const sf::Vector2i currentPos = mouseMoved->position;
        const sf::Vector2i delta = currentPos - m_lastMousePos;
        if (m_sliderDragging && m_activeSlider >= 0) {
            updateSliderFromMouse(m_activeSlider, static_cast<float>(currentPos.x));
        } else if (!m_uiCaptureMouse && m_draggingRotate) {
            m_cameraYawTarget += static_cast<float>(delta.x) * kRotateSensitivity;
            m_cameraPitchTarget = std::clamp(m_cameraPitchTarget + static_cast<float>(delta.y) * kRotateSensitivity, -1.2f, 1.2f);
            if (m_mouseDownOnCanvas) {
                const float distSq = static_cast<float>(delta.x * delta.x + delta.y * delta.y);
                m_leftDragDistanceSquared += distSq;
            }
        } else if (!m_uiCaptureMouse && m_draggingPan) {
            m_cameraPanTarget += sf::Vector2f(static_cast<float>(delta.x) * kPanSensitivity,
                                              static_cast<float>(delta.y) * kPanSensitivity);
        }
        m_lastMousePos = currentPos;
        return;
    }
}

void SimulationApp::handleKeyPressed(sf::Keyboard::Key key) {
    if (key == sf::Keyboard::Key::Escape) {
        m_window.close();
    } else if (key == sf::Keyboard::Key::Space) {
        m_paused = !m_paused;
    } else if (key == sf::Keyboard::Key::S) {
        if (m_paused) {
            m_singleStepRequested = true;
        }
    } else if (key == sf::Keyboard::Key::R) {
        m_cameraYaw = m_cameraYawTarget = 0.3f;
        m_cameraPitch = m_cameraPitchTarget = 0.5f;
        m_cameraZoom = m_cameraZoomTarget = 420.0f;
        m_cameraPan = m_cameraPanTarget = sf::Vector2f(0.0f, 0.0f);
    } else if (key == sf::Keyboard::Key::T) {
        cycleTheme();
    }
}

void SimulationApp::updateSimulation() {
    if (!m_simulation || m_reachedEnd) {
        return;
    }

    const bool allowAutomaticStep = !m_paused &&
                                    (m_stepClock.getElapsedTime().asSeconds() >= m_options.stepIntervalSeconds);
    if (!allowAutomaticStep && !m_singleStepRequested) {
        return;
    }

    const bool reachedLimit = m_stepsCompleted >= m_options.maxTimesteps;
    const bool modelFinished = m_simulation->finished();
    const bool shouldStopNow = reachedLimit || (modelFinished && !m_options.forceFullDuration);
    if (shouldStopNow) {
        m_reachedEnd = true;
        refreshSummaryText();
        return;
    }

    if (!m_singleStepRequested) {
        m_stepClock.restart();
    }
    m_singleStepRequested = false;

    ++m_stepsCompleted;
    m_simulation->step();
    const SEIRSCompartmentCounts counts = m_simulation->getCompartmentCounts();
    m_telemetry.record(m_stepsCompleted, counts);
    if (m_stepCallback) {
        m_stepCallback(m_stepsCompleted, counts);
    }

    const bool reachedLimitAfterStep = m_stepsCompleted >= m_options.maxTimesteps;
    const bool modelFinishedAfterStep = m_simulation->finished();
    if (reachedLimitAfterStep || (modelFinishedAfterStep && !m_options.forceFullDuration)) {
        m_reachedEnd = true;
        refreshSummaryText();
    }
}

void SimulationApp::draw() {
    updateCameraSmoothing();
    m_window.clear(m_activeTheme.sceneBackground);
    drawEdges(m_window);
    drawNodes(m_window);
    drawControlPanel(m_window);
    drawInfectionTrend(m_window);
    updateOverlay();
    if (m_font.getInfo().family != "" && !m_overlayText.getString().isEmpty()) {
        m_window.draw(m_overlayText);
    }
    if (!m_summaryText.getString().isEmpty()) {
        const sf::FloatRect bounds = m_summaryText.getLocalBounds();
        constexpr float margin = 16.0f;
        const float x = margin - bounds.position.x;
        const float y = static_cast<float>(m_window.getSize().y) - bounds.size.y - bounds.position.y - margin;
        m_summaryText.setPosition(sf::Vector2f(x, y));
        m_window.draw(m_summaryText);
    }
    m_window.display();
}

void SimulationApp::drawEdges(sf::RenderTarget& target) {
    if (!m_graph || m_graph->edges.empty()) {
        return;
    }

    sf::VertexArray lines(sf::PrimitiveType::Lines, m_graph->edges.size() * 2);
    size_t idx = 0;
    for (const auto& edge : m_graph->edges) {
        const Node& a = m_graph->nodes[edge.u];
        const Node& b = m_graph->nodes[edge.v];
        float depthA = 0.0f;
        float depthB = 0.0f;
        const sf::Vector2f pa = projectPoint(a, depthA);
        const sf::Vector2f pb = projectPoint(b, depthB);
        const float weightAlpha = std::clamp(edge.weight, 0.0f, 1.0f);
        sf::Color color(60, 95, 140, static_cast<std::uint8_t>(45 + 110 * weightAlpha));
        const bool highlightEdge = (m_selectedNode >= 0) &&
                                   (edge.u == m_selectedNode || edge.v == m_selectedNode);
        if (highlightEdge) {
            color = sf::Color(250, 230, 160, 225);
        } else if (m_selectedNode >= 0) {
            color.a = static_cast<std::uint8_t>(color.a * 0.25f);
        }
        lines[idx].position = pa;
        lines[idx].color = color;
        ++idx;
        lines[idx].position = pb;
        lines[idx].color = color;
        ++idx;
    }
    target.draw(lines);
}

void SimulationApp::drawNodes(sf::RenderTarget& target) {
    if (!m_graph || m_graph->nodes.empty()) {
        return;
    }
    if (m_nodeColorCache.size() != m_graph->nodes.size()) {
        m_nodeColorCache.assign(m_graph->nodes.size(), sf::Color(80, 140, 220));
    }
    const float pulse = std::sin(m_visualClock.getElapsedTime().asSeconds() * 3.0f) * 0.3f + 0.7f;
    struct ProjectedNode {
        sf::Vector2f pos;
        float depth;
        int index;
    };
    std::vector<ProjectedNode> buffer;
    buffer.reserve(m_graph->nodes.size());
    for (const auto& node : m_graph->nodes) {
        float depth = 0.0f;
        const sf::Vector2f projected = projectPoint(node, depth);
        buffer.push_back({projected, depth, node.id});
    }
    std::sort(buffer.begin(), buffer.end(), [](const ProjectedNode& lhs, const ProjectedNode& rhs) {
        return lhs.depth < rhs.depth;
    });

    for (const auto& projected : buffer) {
        const Node& node = m_graph->nodes[projected.index];
        const VisualDescriptor descriptor = m_graph->describeNodeVisual(projected.index);
        sf::Color targetColor = computeNodeColor(node, pulse);
        sf::Color displayColor = targetColor;
        if (projected.index >= 0 && projected.index < static_cast<int>(m_nodeColorCache.size())) {
            displayColor = lerpColor(m_nodeColorCache[projected.index], targetColor, 0.2f);
            m_nodeColorCache[projected.index] = displayColor;
        }
        bool isSelected = (projected.index == m_selectedNode);
        bool isNeighbor = false;
        if (!isSelected && m_selectedNode >= 0 && projected.index >= 0 &&
            projected.index < static_cast<int>(m_neighborHighlight.size())) {
            isNeighbor = (m_neighborHighlight[projected.index] != 0);
        }
        float radius = 3.0f + descriptor.size * 0.25f;
        radius = std::clamp(radius, 3.0f, 16.0f);
        if (isSelected) {
            radius += 3.0f;
        } else if (isNeighbor) {
            radius += 1.5f;
        }
        sf::CircleShape circle(radius);
        circle.setOrigin(sf::Vector2f(radius, radius));
        circle.setPosition(projected.pos);
        if (isNeighbor && !isSelected) {
            displayColor = lerpColor(displayColor, sf::Color(255, 255, 255, displayColor.a), 0.25f);
        }
        circle.setFillColor(displayColor);
        if (isSelected) {
            circle.setOutlineColor(sf::Color(255, 255, 210));
            circle.setOutlineThickness(2.6f);
        } else if (isNeighbor) {
            circle.setOutlineColor(sf::Color(220, 230, 255, 200));
            circle.setOutlineThickness(1.8f);
        } else {
            circle.setOutlineColor(sf::Color(15, 15, 20, 200));
            circle.setOutlineThickness(1.0f);
        }
        if (isSelected) {
            sf::CircleShape glow(radius + 6.0f);
            glow.setOrigin(sf::Vector2f(radius + 6.0f, radius + 6.0f));
            glow.setPosition(projected.pos);
            sf::Color glowColor = displayColor;
            glowColor.a = 50;
            glow.setFillColor(glowColor);
            target.draw(glow);
        }
        target.draw(circle);
    }
}

void SimulationApp::drawControlPanel(sf::RenderTarget& target) {
    const sf::Vector2u windowSize = m_window.getSize();
    const float padding = 12.0f;
    const float panelWidth = 330.0f;
    const float sliderRowHeight = 50.0f;
    const float headerHeight = 28.0f;
    const float buttonHeight = 32.0f;
    const float buttonGap = 8.0f;
    const float scenarioHeaderHeight = m_presets.empty() ? 0.0f : 20.0f;
    const float scenarioButtonHeight = m_presets.empty() ? 0.0f : 42.0f;
    const float scenarioSpacing = 6.0f;
     const float scenarioSectionHeight = m_presets.empty()
                                                        ? 0.0f
                                                        : (scenarioHeaderHeight + static_cast<float>(m_presets.size()) * scenarioButtonHeight +
                                                            std::max(0, static_cast<int>(m_presets.size()) - 1) * scenarioSpacing);
     const float scenarioMargin = m_presets.empty() ? 0.0f : padding * 0.4f;
     const float panelHeight = padding * 4.0f + headerHeight + buttonHeight * 2.0f + buttonGap + scenarioSectionHeight + scenarioMargin + static_cast<float>(m_sliders.size()) * (sliderRowHeight + 8.0f);
    const sf::Vector2f panelPos(static_cast<float>(windowSize.x) - panelWidth - padding, padding);
    const sf::Vector2f panelSize(panelWidth, panelHeight);
    m_controlPanelBounds = makeRect(panelPos.x, panelPos.y, panelSize.x, panelSize.y);

    sf::RectangleShape shadow(panelSize);
    shadow.setPosition(panelPos + sf::Vector2f(4.0f, 5.0f));
    shadow.setFillColor(sf::Color(0, 0, 0, 110));
    target.draw(shadow);

    sf::VertexArray panelQuad(sf::PrimitiveType::TriangleStrip, 4);
    panelQuad[0].position = panelPos;
    panelQuad[1].position = sf::Vector2f(panelPos.x + panelSize.x, panelPos.y);
    panelQuad[2].position = sf::Vector2f(panelPos.x, panelPos.y + panelSize.y);
    panelQuad[3].position = sf::Vector2f(panelPos.x + panelSize.x, panelPos.y + panelSize.y);
    panelQuad[0].color = panelQuad[1].color = m_activeTheme.panelTop;
    panelQuad[2].color = panelQuad[3].color = m_activeTheme.panelBottom;
    target.draw(panelQuad);

    sf::RectangleShape border(panelSize);
    border.setPosition(panelPos);
    border.setFillColor(sf::Color::Transparent);
    border.setOutlineColor(m_activeTheme.panelOutline);
    border.setOutlineThickness(1.0f);
    target.draw(border);

    sf::Text title(m_font, "Simulation Controls", 18u);
    title.setFillColor(m_activeTheme.textPrimary);
    title.setPosition(sf::Vector2f(panelPos.x + padding, panelPos.y + padding));
    target.draw(title);

    sf::RectangleShape divider(sf::Vector2f(panelWidth - padding * 2.0f, 1.0f));
    divider.setPosition(sf::Vector2f(panelPos.x + padding, panelPos.y + padding + headerHeight));
    divider.setFillColor(m_activeTheme.panelOutline);
    target.draw(divider);

    const float buttonWidth = (panelWidth - padding * 3.0f) / 2.0f;
    const float buttonTop = panelPos.y + padding + headerHeight + 6.0f;
    m_pauseButtonBounds = makeRect(panelPos.x + padding,
                                   buttonTop,
                                   buttonWidth,
                                   buttonHeight);
    m_applyButtonBounds = makeRect(panelPos.x + padding * 2.0f + buttonWidth,
                                   buttonTop,
                                   buttonWidth,
                                   buttonHeight);
    drawButton(target, m_pauseButtonBounds, m_paused ? "Resume" : "Pause", m_paused);
    drawButton(target, m_applyButtonBounds, "Apply & Restart", true);

    const float defaultsTop = buttonTop + buttonHeight + buttonGap;
    m_defaultsButtonBounds = makeRect(panelPos.x + padding,
                                      defaultsTop,
                                      panelWidth - padding * 2.0f,
                                      buttonHeight);
    drawButton(target, m_defaultsButtonBounds, "Use COVID defaults", false);

    const float rowWidth = panelWidth - padding * 2.0f;
    float cursorY = defaultsTop + buttonHeight + padding * 0.8f;

    if (!m_presets.empty()) {
        m_presetButtonBounds.assign(m_presets.size(), sf::FloatRect{});
        sf::Text presetTitle(m_font, "Scenario presets", 14u);
        presetTitle.setFillColor(m_activeTheme.textPrimary);
        presetTitle.setPosition(sf::Vector2f(panelPos.x + padding, cursorY));
        target.draw(presetTitle);
        cursorY += scenarioHeaderHeight;

        for (size_t i = 0; i < m_presets.size(); ++i) {
            sf::FloatRect presetBounds = makeRect(panelPos.x + padding, cursorY, rowWidth, scenarioButtonHeight);
            m_presetButtonBounds[i] = presetBounds;
            sf::RectangleShape presetBg(presetBounds.size);
            presetBg.setPosition(presetBounds.position);
            presetBg.setFillColor(sf::Color(20, 28, 48, 220));
            presetBg.setOutlineColor(m_activeTheme.panelOutline);
            presetBg.setOutlineThickness(1.0f);
            target.draw(presetBg);

            sf::Text nameText(m_font, m_presets[i].name, 13u);
            nameText.setFillColor(m_activeTheme.textPrimary);
            nameText.setPosition(sf::Vector2f(presetBounds.position.x + 10.0f, presetBounds.position.y + 6.0f));
            target.draw(nameText);

            sf::Text subtitleText(m_font, m_presets[i].subtitle, 11u);
            subtitleText.setFillColor(m_activeTheme.textMuted);
            subtitleText.setPosition(sf::Vector2f(presetBounds.position.x + 10.0f, presetBounds.position.y + 22.0f));
            target.draw(subtitleText);

            cursorY += scenarioButtonHeight;
            if (i + 1 < m_presets.size()) {
                cursorY += scenarioSpacing;
            }
        }
        cursorY += padding * 0.4f;
    } else {
        m_presetButtonBounds.clear();
    }

    for (size_t i = 0; i < m_sliders.size(); ++i) {
        sf::FloatRect row = makeRect(panelPos.x + padding, cursorY, rowWidth, sliderRowHeight);
        drawSlider(target, m_sliders[i], row, (i % 2) == 1);
        cursorY += sliderRowHeight + 8.0f;
    }

}

void SimulationApp::drawButton(sf::RenderTarget& target,
                               const sf::FloatRect& bounds,
                               const std::string& label,
                               bool accent) const {
    const sf::Color baseColor = accent ? m_activeTheme.buttonAccent : m_activeTheme.buttonPrimary;
    const sf::Color borderColor = m_activeTheme.panelOutline;
    sf::RectangleShape shape(bounds.size);
    shape.setPosition(bounds.position);
    shape.setFillColor(baseColor);
    shape.setOutlineColor(borderColor);
    shape.setOutlineThickness(1.2f);
    target.draw(shape);

    sf::Text text(m_font, label, 14u);
    text.setFillColor(m_activeTheme.textPrimary);
    text.setPosition(sf::Vector2f(bounds.position.x + 8.0f,
                                  bounds.position.y + std::max(0.0f, (bounds.size.y - 18.0f) / 2.0f)));
    target.draw(text);
}

void SimulationApp::drawSlider(sf::RenderTarget& target,
                               SliderControl& slider,
                               const sf::FloatRect& rowBounds,
                               bool alternate) {
    const sf::Color baseColor = alternate ? sf::Color(m_activeTheme.panelBottom.r, m_activeTheme.panelBottom.g, m_activeTheme.panelBottom.b, m_activeTheme.panelBottom.a)
                                          : sf::Color(m_activeTheme.panelTop.r, m_activeTheme.panelTop.g, m_activeTheme.panelTop.b, m_activeTheme.panelTop.a);
    sf::RectangleShape background(rowBounds.size);
    background.setPosition(rowBounds.position);
    background.setFillColor(baseColor);
    background.setOutlineColor(sf::Color(60, 90, 140, 140));
    background.setOutlineThickness(1.0f);
    target.draw(background);

    const float currentMin = slider.minProvider ? slider.minProvider() : slider.minValue;
    float currentMax = slider.maxProvider ? slider.maxProvider() : slider.maxValue;
    if (currentMax <= currentMin) {
        currentMax = currentMin + 0.0001f;
    }
    slider.cachedMin = currentMin;
    slider.cachedMax = currentMax;
    const float value = slider.getter ? slider.getter() : currentMin;
    const float range = currentMax - currentMin;
    const float ratio = (range > 0.0f) ? std::clamp((value - currentMin) / range, 0.0f, 1.0f) : 0.0f;

    sf::Text labelText(m_font, slider.label, 14u);
    labelText.setFillColor(m_activeTheme.textPrimary);
    labelText.setPosition(sf::Vector2f(rowBounds.position.x + 10.0f,
                                       rowBounds.position.y + 6.0f));
    target.draw(labelText);

    std::ostringstream oss;
    if (slider.integer) {
        oss << static_cast<int>(std::round(value));
    } else {
        oss << std::fixed << std::setprecision(3) << value;
    }
    if (!slider.units.empty()) {
        oss << " " << slider.units;
    }
    sf::Text valueText(m_font, oss.str(), 14u);
    valueText.setFillColor(m_activeTheme.textMuted);
    const sf::FloatRect valueBounds = valueText.getLocalBounds();
    const float valueX = rowBounds.position.x + rowBounds.size.x - valueBounds.size.x - 16.0f;
    valueText.setPosition(sf::Vector2f(valueX - valueBounds.position.x,
                                       rowBounds.position.y + 6.0f - valueBounds.position.y));
    target.draw(valueText);

    const float trackLeft = rowBounds.position.x + 14.0f;
    const float trackWidth = rowBounds.size.x - 28.0f;
    const float trackHeight = 8.0f;
    const float trackTop = rowBounds.position.y + rowBounds.size.y - trackHeight - 14.0f;
    slider.trackBounds = makeRect(trackLeft, trackTop, trackWidth, trackHeight);

    sf::RectangleShape trackBg(sf::Vector2f(trackWidth, trackHeight));
    trackBg.setPosition(sf::Vector2f(trackLeft, trackTop));
    trackBg.setFillColor(sf::Color(12, 18, 32, 220));
    trackBg.setOutlineColor(m_activeTheme.panelOutline);
    trackBg.setOutlineThickness(1.0f);
    target.draw(trackBg);

    sf::RectangleShape trackFill(sf::Vector2f(trackWidth * ratio, trackHeight));
    trackFill.setPosition(sf::Vector2f(trackLeft, trackTop));
    trackFill.setFillColor(m_activeTheme.buttonAccent);
    target.draw(trackFill);

    const float handleRadius = 9.0f;
    const float handleCenterX = trackLeft + trackWidth * ratio;
    sf::CircleShape handle(handleRadius);
    handle.setPointCount(40);
    handle.setOrigin(sf::Vector2f(handleRadius, handleRadius));
    handle.setPosition(sf::Vector2f(handleCenterX, trackTop + trackHeight / 2.0f));
    handle.setFillColor(sf::Color(245, 247, 255, 240));
    handle.setOutlineColor(m_activeTheme.buttonAccent);
    handle.setOutlineThickness(1.6f);
    target.draw(handle);
}

void SimulationApp::drawInfectionTrend(sf::RenderTarget& target) {
    const auto& history = m_telemetry.infectiousHistory;
    if (history.empty()) {
        return;
    }
    const size_t maxSamples = 160;
    const size_t count = std::min(history.size(), maxSamples);
    const float width = 260.0f;
    const float height = 110.0f;
    const float padding = 18.0f;
    const float panelLeft = (m_controlPanelBounds.size.x > 0.0f)
                                ? m_controlPanelBounds.position.x
                                : static_cast<float>(m_window.getSize().x);
    const float left = std::max(padding, panelLeft - width - padding - 12.0f);
    const float top = static_cast<float>(m_window.getSize().y) - height - padding;

    sf::RectangleShape background(sf::Vector2f(width, height));
    background.setPosition(sf::Vector2f(left, top));
    sf::Color chartFill = m_activeTheme.chartFill;
    chartFill.a = std::min<std::uint8_t>(255, static_cast<std::uint8_t>(std::max(180, static_cast<int>(chartFill.a))));
    background.setFillColor(chartFill);
    background.setOutlineColor(m_activeTheme.panelOutline);
    background.setOutlineThickness(1.0f);
    target.draw(background);

    int maxValue = 1;
    const size_t start = history.size() - count;
    for (size_t i = start; i < history.size(); ++i) {
        maxValue = std::max(maxValue, history[i]);
    }

    if (maxValue <= 0) {
        return;
    }

    const float labelHeight = 22.0f;
    const float footerHeight = 16.0f;
    const float plotLeft = left + 12.0f;
    const float plotWidth = width - 24.0f;
    const float plotTop = top + labelHeight;
    const float plotHeight = std::max(20.0f, height - labelHeight - footerHeight);
    const float plotBottom = plotTop + plotHeight;

    sf::RectangleShape xAxis(sf::Vector2f(plotWidth, 1.0f));
    xAxis.setPosition(sf::Vector2f(plotLeft, plotBottom));
    xAxis.setFillColor(sf::Color(140, 170, 210, 120));
    target.draw(xAxis);

    sf::VertexArray line(sf::PrimitiveType::LineStrip, count);
    for (size_t i = 0; i < count; ++i) {
        const float ratio = static_cast<float>(history[start + i]) / static_cast<float>(maxValue);
        const float x = plotLeft + ((count > 1) ? (static_cast<float>(i) / static_cast<float>(count - 1)) * plotWidth : 0.0f);
        const float y = plotBottom - ratio * plotHeight;
        line[i].position = sf::Vector2f(x, y);
        line[i].color = m_activeTheme.chartLine;
    }
    target.draw(line);

    const int currentValue = history.back();
    sf::Text label(m_font, "Active infections", 14u);
    label.setFillColor(m_activeTheme.textPrimary);
    label.setOutlineColor(sf::Color(0, 0, 0, 160));
    label.setOutlineThickness(1.0f);
    label.setPosition(sf::Vector2f(left + 10.0f, top + 4.0f));
    target.draw(label);

    std::ostringstream statsStream;
    statsStream << "max " << maxValue << "  |  current " << currentValue;
    sf::Text stats(m_font, statsStream.str(), 12u);
    stats.setFillColor(m_activeTheme.textPrimary);
    stats.setOutlineColor(sf::Color(0, 0, 0, 140));
    stats.setOutlineThickness(0.8f);
    stats.setPosition(sf::Vector2f(left + 10.0f, top + 22.0f));
    target.draw(stats);

    sf::Text zeroText(m_font, "0", 12u);
    zeroText.setFillColor(m_activeTheme.textPrimary);
    zeroText.setOutlineColor(sf::Color(0, 0, 0, 140));
    zeroText.setOutlineThickness(0.8f);
    const sf::FloatRect zeroBounds = zeroText.getLocalBounds();
    zeroText.setPosition(sf::Vector2f(plotLeft - zeroBounds.size.x - 4.0f - zeroBounds.position.x,
                                      plotBottom - zeroBounds.size.y - zeroBounds.position.y));
    target.draw(zeroText);

    sf::Text peakText(m_font, std::to_string(maxValue), 12u);
    peakText.setFillColor(m_activeTheme.textPrimary);
    peakText.setOutlineColor(sf::Color(0, 0, 0, 140));
    peakText.setOutlineThickness(0.8f);
    const sf::FloatRect peakBounds = peakText.getLocalBounds();
    peakText.setPosition(sf::Vector2f(plotLeft - peakBounds.size.x - 4.0f - peakBounds.position.x,
                                      plotTop - peakBounds.position.y - 2.0f));
    target.draw(peakText);
}

void SimulationApp::handleUiClick(const sf::Vector2i& position) {
    const sf::Vector2f pos(static_cast<float>(position.x), static_cast<float>(position.y));

    if (m_pauseButtonBounds.contains(pos)) {
        m_paused = !m_paused;
        return;
    }
    if (m_applyButtonBounds.contains(pos)) {
        rebuildSimulation(m_pendingParams, false);
        return;
    }
    if (m_defaultsButtonBounds.contains(pos)) {
        restoreDefaultParameters();
        return;
    }
    const int presetIndex = presetButtonIndexAtPosition(pos);
    if (presetIndex >= 0) {
        applyPreset(static_cast<size_t>(presetIndex));
        return;
    }
}

void SimulationApp::handleSceneClick(const sf::Vector2i& position) {
    const sf::Vector2f screenPos(static_cast<float>(position.x), static_cast<float>(position.y));
    const int nodeIndex = pickNodeAtPosition(screenPos);
    if (nodeIndex >= 0) {
        updateSelection(nodeIndex);
    } else {
        clearSelection();
    }
}

int SimulationApp::pickNodeAtPosition(const sf::Vector2f& position) const {
    if (!m_graph) {
        return -1;
    }
    int bestNode = -1;
    float bestDistSq = std::numeric_limits<float>::max();
    for (const auto& node : m_graph->nodes) {
        float depth = 0.0f;
        const sf::Vector2f projected = projectPoint(node, depth);
        const float dx = projected.x - position.x;
        const float dy = projected.y - position.y;
        const float distSq = dx * dx + dy * dy;
        const VisualDescriptor descriptor = m_graph->describeNodeVisual(node.id);
        float radius = 3.0f + descriptor.size * 0.25f;
        radius = std::clamp(radius, 3.0f, 16.0f) + 5.0f;
        if (distSq <= radius * radius && distSq < bestDistSq) {
            bestDistSq = distSq;
            bestNode = node.id;
        }
    }
    return bestNode;
}

void SimulationApp::updateSelection(int nodeIndex) {
    if (!m_graph || nodeIndex < 0 || nodeIndex >= static_cast<int>(m_graph->nodes.size())) {
        clearSelection();
        return;
    }
    m_selectedNode = nodeIndex;
    m_neighborHighlight.assign(m_graph->nodes.size(), 0);
    const auto& neighbors = m_graph->adj[nodeIndex];
    for (int neighbor : neighbors) {
        if (neighbor >= 0 && neighbor < static_cast<int>(m_neighborHighlight.size())) {
            m_neighborHighlight[neighbor] = 1;
        }
    }
    focusCameraOnNode(nodeIndex);
}

void SimulationApp::clearSelection() {
    m_selectedNode = -1;
    m_neighborHighlight.clear();
}

void SimulationApp::focusCameraOnNode(int nodeIndex) {
    if (!m_graph || nodeIndex < 0 || nodeIndex >= static_cast<int>(m_graph->nodes.size())) {
        return;
    }
    float depth = 0.0f;
    const sf::Vector2f projected = projectPoint(m_graph->nodes[nodeIndex], depth);
    const sf::Vector2f center(static_cast<float>(m_window.getSize().x) / 2.0f,
                              static_cast<float>(m_window.getSize().y) / 2.0f);
    const sf::Vector2f delta = center - projected;
    m_cameraPanTarget += delta * 0.4f;
}

void SimulationApp::updateOverlay() {
    if (!ensureFontLoaded()) {
        return;
    }
    const SEIRSCompartmentCounts counts = m_telemetry.compartmentHistory.empty()
                                              ? (m_simulation ? m_simulation->getCompartmentCounts() : SEIRSCompartmentCounts{})
                                              : m_telemetry.compartmentHistory.back();
    std::ostringstream oss;
    oss << "Step " << m_telemetry.lastTimestep << "/" << m_options.maxTimesteps
        << (m_paused ? " (paused)" : "") << "\n";
    oss << "S:" << counts.susceptible
        << " E:" << counts.exposed
        << " I:" << counts.infectious
        << " R:" << counts.recovered << "\n";
    oss << "Controls: Space pause | S single-step | R reset view | LMB rotate | RMB pan | Wheel zoom";
    m_overlayText.setString(oss.str());
    m_overlayText.setFillColor(m_activeTheme.textPrimary);
    m_overlayText.setPosition(sf::Vector2f(16.0f, 16.0f));
}

void SimulationApp::refreshSummaryText() {
    if (!ensureFontLoaded()) {
        return;
    }
    if (!m_reachedEnd) {
        m_summaryText.setString("");
        return;
    }
    const epi::EpidemiologicalSummary summary = epi::buildEpidemiologicalSummary(m_telemetry, m_graph.get(), m_currentParams);
    m_summaryText.setString(epi::formatEpidemiologicalSummary(summary));
    m_summaryText.setFillColor(m_activeTheme.textMuted);
}

bool SimulationApp::ensureFontLoaded() {
    if (!m_font.getInfo().family.empty()) {
        return true;
    }
    const std::array<const char*, 4> candidates = {
        "config/DejaVuSans.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/calibri.ttf"};
    for (const char* path : candidates) {
        if (m_font.openFromFile(path)) {
            return true;
        }
    }
    return false;
}

void SimulationApp::buildSliderControls() {
    m_sliders.clear();
    m_sliders.push_back(SliderControl{
        "Population", "agents", 200.0f, 5000.0f, true,
        [this]() { return static_cast<float>(m_pendingParams.population); },
        [this](float v) {
            const int population = std::max(200, std::min(5000, static_cast<int>(std::round(v))));
            m_pendingParams.population = population;
            m_pendingParams.initialInfected = std::min(m_pendingParams.initialInfected, std::max(1, population - 1));
            m_pendingParams.reseedCount = std::min(m_pendingParams.reseedCount, std::max(0, population / 2));
        }});
    m_sliders.back().cachedMin = m_sliders.back().minValue;
    m_sliders.back().cachedMax = m_sliders.back().maxValue;

    m_sliders.push_back(SliderControl{
        "Initial infected", "agents", 1.0f, 200.0f, true,
        [this]() { return static_cast<float>(m_pendingParams.initialInfected); },
        [this](float v) {
            const int maxSeed = std::max(1, m_pendingParams.population - 1);
            const int infected = std::max(1, std::min(maxSeed, static_cast<int>(std::round(v))));
            m_pendingParams.initialInfected = infected;
        },
        nullptr,
        [this]() { return static_cast<float>(std::max(1, m_pendingParams.population - 1)); }});
    m_sliders.back().cachedMin = m_sliders.back().minValue;
    m_sliders.back().cachedMax = m_sliders.back().maxValue;

    m_sliders.push_back(SliderControl{
        "Beta (per contact)", "", 0.01f, 0.5f, false,
        [this]() { return m_pendingParams.infectionProbability; },
        [this](float v) {
            m_pendingParams.infectionProbability = std::clamp(v, 0.005f, 0.5f);
        }});
    m_sliders.back().cachedMin = m_sliders.back().minValue;
    m_sliders.back().cachedMax = m_sliders.back().maxValue;

    m_sliders.push_back(SliderControl{
        "Incubation (days)", "days", 1.0f, 14.0f, true,
        [this]() { return static_cast<float>(m_pendingParams.incubationPeriod); },
        [this](float v) {
            m_pendingParams.incubationPeriod = std::max(1, std::min(21, static_cast<int>(std::round(v))));
        }});
    m_sliders.back().cachedMin = m_sliders.back().minValue;
    m_sliders.back().cachedMax = m_sliders.back().maxValue;

    m_sliders.push_back(SliderControl{
        "Infection duration", "days", 2.0f, 28.0f, true,
        [this]() { return static_cast<float>(m_pendingParams.infectionDuration); },
        [this](float v) {
            m_pendingParams.infectionDuration = std::max(2, std::min(35, static_cast<int>(std::round(v))));
        }});
    m_sliders.back().cachedMin = m_sliders.back().minValue;
    m_sliders.back().cachedMax = m_sliders.back().maxValue;

    m_sliders.push_back(SliderControl{
        "Immunity duration", "days", 50.0f, 1200.0f, true,
        [this]() { return static_cast<float>(m_pendingParams.immunityDuration); },
        [this](float v) {
            m_pendingParams.immunityDuration = std::max(20, std::min(2000, static_cast<int>(std::round(v))));
        }});
    m_sliders.back().cachedMin = m_sliders.back().minValue;
    m_sliders.back().cachedMax = m_sliders.back().maxValue;

    m_sliders.push_back(SliderControl{
        "Reseed interval", "steps", 0.0f, 1000.0f, true,
        [this]() { return static_cast<float>(m_pendingParams.reseedInterval); },
        [this](float v) {
            m_pendingParams.reseedInterval = std::max(0, std::min(2000, static_cast<int>(std::round(v))));
        }});
    m_sliders.back().cachedMin = m_sliders.back().minValue;
    m_sliders.back().cachedMax = m_sliders.back().maxValue;

    m_sliders.push_back(SliderControl{
        "Reseed count", "agents", 0.0f, 200.0f, true,
        [this]() { return static_cast<float>(m_pendingParams.reseedCount); },
        [this](float v) {
            const int maxCount = std::max(0, m_pendingParams.population / 2);
            m_pendingParams.reseedCount = std::max(0, std::min(maxCount, static_cast<int>(std::round(v))));
        },
        nullptr,
        [this]() { return static_cast<float>(std::max(0, m_pendingParams.population / 2)); }});
    m_sliders.back().cachedMin = m_sliders.back().minValue;
    m_sliders.back().cachedMax = m_sliders.back().maxValue;
}

void SimulationApp::initializeThemes() {
    m_themes.clear();
    m_themes.push_back(Theme{
        sf::Color(10, 12, 28),
        sf::Color(54, 70, 110, 235),
        sf::Color(18, 24, 42, 235),
        sf::Color(130, 160, 215, 160),
        sf::Color(230, 236, 255),
        sf::Color(255, 235, 210),
        sf::Color(44, 64, 100, 220),
        sf::Color(92, 130, 210, 235),
        sf::Color(12, 18, 32, 210),
        sf::Color(120, 200, 255, 235)});

    m_themes.push_back(Theme{
        sf::Color(240, 242, 248),
        sf::Color(255, 255, 255, 230),
        sf::Color(225, 232, 245, 230),
        sf::Color(160, 180, 210, 200),
        sf::Color(45, 50, 70),
        sf::Color(90, 100, 130),
        sf::Color(210, 216, 233, 240),
        sf::Color(140, 170, 240, 235),
        sf::Color(230, 234, 244, 220),
        sf::Color(100, 140, 230, 235)});

    m_themes.push_back(Theme{
        sf::Color(6, 8, 20),
        sf::Color(30, 16, 70, 240),
        sf::Color(10, 8, 25, 235),
        sf::Color(120, 80, 210, 200),
        sf::Color(210, 255, 245),
        sf::Color(180, 220, 255),
        sf::Color(30, 20, 60, 230),
        sf::Color(110, 255, 200, 235),
        sf::Color(20, 14, 40, 210),
        sf::Color(110, 255, 220, 235)});

    applyTheme(0);
}

void SimulationApp::initializePresets() {
    m_presets.clear();

    ScenarioPreset early;
    early.name = "COVID-19 Early";
    early.subtitle = "Wild-type baseline";
    early.params = m_defaultParams;
    m_presets.push_back(early);

    ScenarioPreset delta;
    delta.name = "Delta Surge";
    delta.subtitle = "High beta, dense travel";
    delta.params = m_defaultParams;
    delta.params.infectionProbability = 0.38f;
    delta.params.incubationPeriod = 4;
    delta.params.infectionDuration = 8;
    delta.params.immunityDuration = 180;
    delta.params.reseedInterval = 30;
    delta.params.reseedCount = 18;
    m_presets.push_back(delta);

    ScenarioPreset school;
    school.name = "School reopening";
    school.subtitle = "Young clusters, frequent reseed";
    school.params = m_defaultParams;
    school.params.population = 800;
    school.params.initialInfected = 12;
    school.params.infectionProbability = 0.26f;
    school.params.incubationPeriod = 4;
    school.params.infectionDuration = 6;
    school.params.immunityDuration = 150;
    school.params.reseedInterval = 20;
    school.params.reseedCount = 12;
    m_presets.push_back(school);

    m_presetButtonBounds.assign(m_presets.size(), sf::FloatRect{});
}

void SimulationApp::applyTheme(size_t index) {
    if (m_themes.empty()) {
        return;
    }
    m_themeIndex = index % m_themes.size();
    m_activeTheme = m_themes[m_themeIndex];
    m_overlayText.setFillColor(m_activeTheme.textPrimary);
    m_summaryText.setFillColor(m_activeTheme.textMuted);
}

void SimulationApp::cycleTheme() {
    if (m_themes.empty()) {
        return;
    }
    applyTheme((m_themeIndex + 1) % m_themes.size());
}

void SimulationApp::restoreDefaultParameters() {
    m_pendingParams = m_defaultParams;
    rebuildSimulation(m_defaultParams, false);
}

void SimulationApp::applyPreset(size_t index) {
    if (index >= m_presets.size()) {
        return;
    }
    m_pendingParams = m_presets[index].params;
    rebuildSimulation(m_pendingParams, false);
}

int SimulationApp::presetButtonIndexAtPosition(const sf::Vector2f& pos) const {
    for (size_t i = 0; i < m_presetButtonBounds.size(); ++i) {
        if (m_presetButtonBounds[i].contains(pos)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int SimulationApp::sliderIndexAtPosition(const sf::Vector2f& pos) const {
    for (size_t i = 0; i < m_sliders.size(); ++i) {
        if (m_sliders[i].trackBounds.contains(pos)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void SimulationApp::beginSliderDrag(int sliderIndex, float mouseX) {
    m_activeSlider = sliderIndex;
    m_sliderDragging = (sliderIndex >= 0);
    if (m_sliderDragging) {
        updateSliderFromMouse(sliderIndex, mouseX);
    }
}

void SimulationApp::updateSliderFromMouse(int sliderIndex, float mouseX) {
    if (sliderIndex < 0 || sliderIndex >= static_cast<int>(m_sliders.size())) {
        return;
    }
    SliderControl& slider = m_sliders[sliderIndex];
    const float left = slider.trackBounds.position.x;
    const float width = slider.trackBounds.size.x;
    if (width <= 0.0f) {
        return;
    }
    const float range = std::max(0.0001f, slider.cachedMax - slider.cachedMin);
    const float ratio = std::clamp((mouseX - left) / width, 0.0f, 1.0f);
    float value = slider.cachedMin + ratio * range;
    if (slider.integer) {
        value = std::round(value);
    }
    if (slider.setter) {
        slider.setter(value);
    }
}

void SimulationApp::endSliderDrag() {
    m_sliderDragging = false;
    m_activeSlider = -1;
}

void SimulationApp::updateCameraSmoothing() {
    const float dt = std::min(0.05f, m_cameraClock.restart().asSeconds());
    const float lerp = std::min(1.0f, dt * 8.0f);
    auto smooth = [lerp](float current, float target) {
        return current + (target - current) * lerp;
    };
    m_cameraYaw = smooth(m_cameraYaw, m_cameraYawTarget);
    m_cameraPitch = smooth(m_cameraPitch, std::clamp(m_cameraPitchTarget, -1.2f, 1.2f));
    m_cameraZoomTarget = std::clamp(m_cameraZoomTarget, kMinZoom, kMaxZoom);
    m_cameraZoom = smooth(m_cameraZoom, m_cameraZoomTarget);
    m_cameraPan.x = smooth(m_cameraPan.x, m_cameraPanTarget.x);
    m_cameraPan.y = smooth(m_cameraPan.y, m_cameraPanTarget.y);
}

sf::Color SimulationApp::computeNodeColor(const Node& node, float pulse) const {
    const sf::Color susceptible(70, 130, 200, 240);
    const sf::Color exposed(230, 200, 120, 235);
    const sf::Color infectedLow(205, 80, 80, 245);
    const sf::Color infectedHigh(240, 150, 120, 245);
    const sf::Color recovered(110, 200, 150, 235);
    const sf::Color waning(100, 185, 195, 225);

    if (node.state == INFECTED) {
        const float infectiousness = std::clamp(node.infectiousness, 0.0f, 1.0f);
        const float pulseFactor = std::clamp((pulse - 0.4f) / 0.8f, 0.0f, 1.0f);
        const sf::Color pulsing = lerpColor(infectedLow, infectedHigh, pulseFactor);
        return lerpColor(pulsing, sf::Color(255, 200, 150, 255), infectiousness * 0.4f);
    }

    if (node.state == RECOVERED) {
        const float immunitySpan = static_cast<float>(std::max(1, m_currentParams.immunityDuration));
        const float waningFactor = std::clamp(static_cast<float>(node.time_infected) / immunitySpan, 0.0f, 1.0f);
        return lerpColor(recovered, waning, waningFactor * 0.6f);
    }

    const bool recentlyExposed = (node.time_infected > 0 && node.infectiousness == 0.0f);
    float exposureFactor = 0.0f;
    if (recentlyExposed) {
        const float incubation = static_cast<float>(std::max(1, m_currentParams.incubationPeriod));
        exposureFactor = std::clamp(static_cast<float>(node.time_infected) / incubation, 0.0f, 1.0f);
    }
    sf::Color base = lerpColor(susceptible, exposed, exposureFactor * 0.85f);
    const float contactGlow = std::clamp(node.contact_factor - 0.8f, 0.0f, 0.4f);
    if (contactGlow > 0.0f) {
        base = lerpColor(base, sf::Color(150, 230, 255, 255), contactGlow);
    }
    return base;
}

sf::Color SimulationApp::lerpColor(const sf::Color& a, const sf::Color& b, float t) const {
    const float clamped = std::clamp(t, 0.0f, 1.0f);
    auto lerpChannel = [clamped](std::uint8_t ca, std::uint8_t cb) {
        const float af = static_cast<float>(ca);
        const float bf = static_cast<float>(cb);
        return static_cast<std::uint8_t>(std::round(af + (bf - af) * clamped));
    };
    return sf::Color(lerpChannel(a.r, b.r),
                     lerpChannel(a.g, b.g),
                     lerpChannel(a.b, b.b),
                     lerpChannel(a.a, b.a));
}

sf::Vector2f SimulationApp::projectPoint(const Node& node, float& depth) const {
    const float cosYaw = std::cos(m_cameraYaw);
    const float sinYaw = std::sin(m_cameraYaw);
    const float cosPitch = std::cos(m_cameraPitch);
    const float sinPitch = std::sin(m_cameraPitch);

    float x = node.x;
    float y = node.y;
    float z = node.z;

    float rotatedX = cosYaw * x + sinYaw * z;
    float rotatedZ = -sinYaw * x + cosYaw * z;
    float rotatedY = cosPitch * y - sinPitch * rotatedZ;
    rotatedZ = sinPitch * y + cosPitch * rotatedZ;

    depth = rotatedZ;

    const sf::Vector2f center(static_cast<float>(m_window.getSize().x) / 2.0f,
                              static_cast<float>(m_window.getSize().y) / 2.0f);
    sf::Vector2f projected(center.x + rotatedX * m_cameraZoom + m_cameraPan.x,
                           center.y + rotatedY * m_cameraZoom + m_cameraPan.y);
    return projected;
}

void SimulationApp::rebuildSimulation(const SimulationParameterSet& params, bool initial) {
    if (!m_builder) {
        return;
    }
    SimulationBuilderResult result = m_builder(params);
    m_graph = std::move(result.graph);
    m_simulation = std::move(result.simulation);
    clearSelection();
    m_nodeColorCache.clear();
    m_currentParams = params;
    if (initial) {
        m_pendingParams = params;
    }
    m_telemetry = SimulationTelemetry{};
    m_stepsCompleted = 0;
    m_reachedEnd = false;
    m_summaryText.setString("");
    if (m_simulation) {
        const SEIRSCompartmentCounts counts = m_simulation->getCompartmentCounts();
        m_telemetry.record(0, counts);
        if (m_stepCallback) {
            m_stepCallback(0, counts);
        }
    }
}
