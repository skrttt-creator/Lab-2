#pragma once

#include <string>
#include <vector>

#include "../app/TransportNetwork.hpp"

class GuiApp {
private:
    struct NodePos {
        float x = 0.5f;
        float y = 0.5f;
    };

    TransportNetwork network;
    std::vector<NodePos> nodePositions;
    int draggedNode = -1;

    // Режим отображения графа: 0 = M, 1 = where, 2 = transpose, 3 = scale, 4 = M + M^T
    int graphViewMode = 0;

    // Поля ввода (Управление)
    char newHubName[128] = "";
    int fromHubIdx = 0;
    int toHubIdx = 1;
    int routeInputMode = 0; // 0 = %, 1 = поток / пропускная способность
    double routeLoadInput = 50.0;
    double routeFlowInput = 250.0;
    double routeCapInput = 500.0;

    // Поля ввода (Вектор узлов)
    int selectedHubIdx = 0;
    double hubLoadInput = 50.0;

    // Поля ввода (Аналитика)
    double overloadThreshold = 80.0;
    double scaleMultiplier = 1.25;

    // Статус и лог тестов/бенчмарков
    std::string statusText = "Готово. Загружена демо-сеть (5 узлов, 6 маршрутов).";
    bool statusIsError = false;
    std::string logOutput;

    void setStatus(const std::string& msg, bool isError = false);
    void resetNodeLayout();
    void syncUiState();

    void renderUI();
    void renderTopBar();
    void renderGraphPanel();
    void renderControlsTab();
    void renderMatrixTab();
    void renderVectorTab();
    void renderAnalyticsTab();
    void renderTestsTab();

public:
    GuiApp();
    int run();
};
