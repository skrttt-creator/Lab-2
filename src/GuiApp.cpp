#include "../include/ui/GuiApp.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d11.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>

#include "../include/testing/Benchmarks.hpp"
#include "../include/testing/Tests.hpp"

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
    HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {

constexpr float kPi = 3.14159265358979323846f;

ID3D11Device* g_pd3dDevice = nullptr;
ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;
IDXGISwapChain* g_pSwapChain = nullptr;
ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;
UINT g_ResizeWidth = 0;
UINT g_ResizeHeight = 0;

void CreateRenderTarget() {
    ID3D11Texture2D* pBackBuffer = nullptr;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    if (pBackBuffer) {
        g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
        pBackBuffer->Release();
    }
}

void CleanupRenderTarget() {
    if (g_mainRenderTargetView) {
        g_mainRenderTargetView->Release();
        g_mainRenderTargetView = nullptr;
    }
}

bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = {
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_0
    };

    HRESULT res = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags,
        featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain,
        &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);

    if (res == DXGI_ERROR_UNSUPPORTED) {
        res = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createDeviceFlags,
            featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain,
            &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    }
    if (res != S_OK) {
        return false;
    }

    CreateRenderTarget();
    return true;
}

void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) {
        return true;
    }

    switch (msg) {
        case WM_SIZE:
            if (wParam == SIZE_MINIMIZED) {
                return 0;
            }
            g_ResizeWidth = static_cast<UINT>(LOWORD(lParam));
            g_ResizeHeight = static_cast<UINT>(HIWORD(lParam));
            return 0;
        case WM_SYSCOMMAND:
            if ((wParam & 0xfff0) == SC_KEYMENU) {
                return 0;
            }
            break;
        case WM_DESTROY:
            ::PostQuitMessage(0);
            return 0;
    }
    return ::DefWindowProcW(hWnd, msg, wParam, lParam);
}

void loadCyrillicFont(ImGuiIO& io) {
    const char* candidates[] = {
        "C:\\Windows\\Fonts\\segoeui.ttf",
        "C:\\Windows\\Fonts\\arial.ttf",
        "C:\\Windows\\Fonts\\tahoma.ttf"
    };
    for (const char* path : candidates) {
        if (std::filesystem::exists(path)) {
            io.Fonts->AddFontFromFileTTF(path, 18.0f, nullptr, io.Fonts->GetGlyphRangesCyrillic());
            return;
        }
    }
}

void toggleNetworkEngine(TransportNetwork& net) {
    StorageEngine nextEng = (net.getEngine() == StorageEngine::AVL)
        ? StorageEngine::Hash
        : StorageEngine::AVL;

    TransportNetwork nextNet(nextEng, 0);
    for (size_t i = 0; i < net.getHubCount(); ++i) {
        nextNet.addHub(net.getHubName(i));
    }

    auto matIt = net.getRouteMatrix().getIterator();
    while (matIt->hasNext()) {
        matIt->next();
        const auto& kv = matIt->getCurrentItem();
        nextNet.setRouteLoad(kv.key.row, kv.key.col, kv.value);
    }

    auto vecIt = net.getHubVector().getIterator();
    while (vecIt->hasNext()) {
        vecIt->next();
        const auto& kv = vecIt->getCurrentItem();
        nextNet.setHubLoad(kv.key, kv.value);
    }

    net = std::move(nextNet);
}

// RAII-перехват std::cout, чтобы выводить лог тестов и бенчмарков прямо в окно.
struct CoutCaptureGuard {
    std::ostringstream buffer;
    std::streambuf* oldBuf;

    CoutCaptureGuard() : oldBuf(std::cout.rdbuf(buffer.rdbuf())) {}
    ~CoutCaptureGuard() { std::cout.rdbuf(oldBuf); }
};

ImU32 loadColorU32(double load, double threshold) {
    if (load > threshold) {
        return IM_COL32(235, 87, 87, 255);   // красный (перегрузка)
    }
    if (load >= 60.0) {
        return IM_COL32(242, 201, 76, 255);  // жёлтый (средняя)
    }
    return IM_COL32(111, 207, 151, 255);     // зелёный (норма)
}

ImVec4 loadColorVec4(double load, double threshold) {
    if (load > threshold) {
        return ImVec4(0.92f, 0.34f, 0.34f, 1.0f);
    }
    if (load >= 60.0) {
        return ImVec4(0.95f, 0.79f, 0.30f, 1.0f);
    }
    return ImVec4(0.44f, 0.81f, 0.59f, 1.0f);
}

bool hubCombo(const char* label, int& currentIdx, const TransportNetwork& net) {
    size_t count = net.getHubCount();
    if (count == 0) {
        ImGui::BeginDisabled();
        if (ImGui::BeginCombo(label, "Нет узлов")) {
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        return false;
    }

    if (currentIdx < 0 || static_cast<size_t>(currentIdx) >= count) {
        currentIdx = 0;
    }

    bool changed = false;
    std::string preview = std::to_string(currentIdx) + ": " + net.getHubName(static_cast<size_t>(currentIdx));
    if (ImGui::BeginCombo(label, preview.c_str())) {
        for (size_t i = 0; i < count; ++i) {
            bool selected = (static_cast<size_t>(currentIdx) == i);
            std::string item = std::to_string(i) + ": " + net.getHubName(i);
            if (ImGui::Selectable(item.c_str(), selected)) {
                currentIdx = static_cast<int>(i);
                changed = true;
            }
            if (selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

} // namespace

GuiApp::GuiApp() : network(StorageEngine::Hash) {
    network.loadDemoNetwork();
    resetNodeLayout();
}

void GuiApp::setStatus(const std::string& msg, bool isError) {
    statusText = msg;
    statusIsError = isError;
}

void GuiApp::resetNodeLayout() {
    size_t n = network.getHubCount();
    nodePositions.clear();
    nodePositions.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if (n == 1) {
            nodePositions.push_back({0.5f, 0.5f});
        } else {
            float angle = -kPi / 2.0f + 2.0f * kPi * static_cast<float>(i) / static_cast<float>(n);
            nodePositions.push_back({
                0.5f + 0.36f * std::cos(angle),
                0.5f + 0.36f * std::sin(angle)
            });
        }
    }
    draggedNode = -1;
}

void GuiApp::syncUiState() {
    size_t n = network.getHubCount();
    if (nodePositions.size() != n) {
        resetNodeLayout();
    }
    if (n == 0) {
        fromHubIdx = 0;
        toHubIdx = 0;
        selectedHubIdx = 0;
    } else {
        int maxIdx = static_cast<int>(n) - 1;
        fromHubIdx = std::clamp(fromHubIdx, 0, maxIdx);
        toHubIdx = std::clamp(toHubIdx, 0, maxIdx);
        selectedHubIdx = std::clamp(selectedHubIdx, 0, maxIdx);
    }
}

void GuiApp::renderTopBar() {
    ImGui::Text("Движок: %s", network.getEngineName().c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::Text("Узлов: %zu | Маршрутов: %zu | Плотность: %.2f%% | Хабов с нагрузкой: %zu",
                network.getHubCount(),
                network.getActiveRouteCount(),
                network.getRouteDensity() * 100.0,
                network.getActiveHubLoadCount());

    if (ImGui::Button("Переключить движок (Hash <-> AVL)")) {
        try {
            toggleNetworkEngine(network);
            setStatus("Движок переключён на " + network.getEngineName() + " с сохранением всех данных.");
        } catch (const std::exception& ex) {
            setStatus(std::string("Ошибка переключения: ") + ex.what(), true);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Демо-сеть")) {
        network.loadDemoNetwork();
        resetNodeLayout();
        setStatus("Загружена демонстрационная сеть (5 городов, 6 маршрутов).");
    }
    ImGui::SameLine();
    if (ImGui::Button("Очистить сеть")) {
        network = TransportNetwork(network.getEngine(), 0);
        resetNodeLayout();
        setStatus("Сеть очищена.");
    }
    ImGui::SameLine();
    if (ImGui::Button("Выровнять граф")) {
        resetNodeLayout();
        setStatus("Узлы графа выровнены по кругу.");
    }
    ImGui::Separator();
}

void GuiApp::renderGraphPanel() {
    ImGui::Text("Визуализация графа (перетаскивайте узлы мышкой):");

    const char* viewModes[] = {
        "Текущая сеть (M)",
        "Перегруженные (where > порог)",
        "Разворот направлений (transpose)",
        "Прогноз трафика (scale)",
        "Слияние (M + M^T)"
    };
    ImGui::SetNextItemWidth(280.0f);
    ImGui::Combo("Режим графа", &graphViewMode, viewModes, 5);

    // Строим матрицу для выбранного режима отображения.
    SparseMatrix<double> displayMatrix = network.getRouteMatrix();
    try {
        if (graphViewMode == 1) {
            displayMatrix = network.getOverloadedRoutes(overloadThreshold);
        } else if (graphViewMode == 2) {
            displayMatrix = network.getReversedRoutes();
        } else if (graphViewMode == 3) {
            displayMatrix = network.simulateLoadChange(scaleMultiplier);
        } else if (graphViewMode == 4) {
            displayMatrix = network.getRouteMatrix().add(network.getReversedRoutes());
        }
    } catch (const std::exception& ex) {
        setStatus(std::string("Ошибка расчёта режима графа: ") + ex.what(), true);
    }

    ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 canvasSize = ImGui::GetContentRegionAvail();
    if (canvasSize.x < 200.0f) canvasSize.x = 200.0f;
    if (canvasSize.y < 200.0f) canvasSize.y = 200.0f;

    ImVec2 canvasEnd(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    draw->AddRectFilled(canvasPos, canvasEnd, IM_COL32(24, 27, 34, 255), 6.0f);
    draw->AddRect(canvasPos, canvasEnd, IM_COL32(60, 68, 82, 255), 6.0f);

    ImGui::InvisibleButton("GraphCanvas", canvasSize, ImGuiButtonFlags_MouseButtonLeft);
    bool isHovered = ImGui::IsItemHovered();
    ImVec2 mouse = ImGui::GetIO().MousePos;

    const float nodeRadius = 24.0f;
    size_t n = network.getHubCount();

    // Преобразование нормализованных координат [0..1] в экранные.
    auto toScreen = [&](size_t idx) -> ImVec2 {
        return ImVec2(
            canvasPos.x + nodePositions[idx].x * canvasSize.x,
            canvasPos.y + nodePositions[idx].y * canvasSize.y
        );
    };

    // Перетаскивание узлов мышкой.
    if (isHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        draggedNode = -1;
        for (size_t i = 0; i < n; ++i) {
            ImVec2 p = toScreen(i);
            float dx = mouse.x - p.x;
            float dy = mouse.y - p.y;
            if (dx * dx + dy * dy <= (nodeRadius + 6.0f) * (nodeRadius + 6.0f)) {
                draggedNode = static_cast<int>(i);
                selectedHubIdx = static_cast<int>(i);
                break;
            }
        }
    }
    if (draggedNode >= 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        float nx = (mouse.x - canvasPos.x) / canvasSize.x;
        float ny = (mouse.y - canvasPos.y) / canvasSize.y;
        nodePositions[static_cast<size_t>(draggedNode)].x = std::clamp(nx, 0.07f, 0.93f);
        nodePositions[static_cast<size_t>(draggedNode)].y = std::clamp(ny, 0.08f, 0.92f);
    } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        draggedNode = -1;
    }

    draw->PushClipRect(canvasPos, canvasEnd, true);

    // 1. Рисуем стрелки активных маршрутов.
    auto it = displayMatrix.getIterator();
    while (it->hasNext()) {
        it->next();
        const auto& kv = it->getCurrentItem();
        size_t u = kv.key.row;
        size_t v = kv.key.col;
        if (u >= n || v >= n || u == v) {
            continue;
        }

        ImVec2 p1 = toScreen(u);
        ImVec2 p2 = toScreen(v);
        float dx = p2.x - p1.x;
        float dy = p2.y - p1.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1.0f) {
            continue;
        }
        float ux = dx / len;
        float uy = dy / len;

        // Если есть встречный маршрут v -> u, слегка сдвигаем линию вбок.
        bool hasReverse = displayMatrix.get(v, u) > 1e-12;
        float sideOffset = hasReverse ? 9.0f : 0.0f;
        float px = -uy * sideOffset;
        float py = ux * sideOffset;

        ImVec2 start(p1.x + ux * (nodeRadius + 2.0f) + px, p1.y + uy * (nodeRadius + 2.0f) + py);
        ImVec2 end(p2.x - ux * (nodeRadius + 4.0f) + px, p2.y - uy * (nodeRadius + 4.0f) + py);

        ImU32 col = loadColorU32(kv.value, overloadThreshold);
        float thickness = (kv.value > overloadThreshold) ? 3.0f : 2.0f;
        draw->AddLine(start, end, col, thickness);

        // Наконечник стрелки.
        const float arrowLen = 11.0f;
        const float arrowHalfW = 5.5f;
        ImVec2 tip = end;
        ImVec2 left(end.x - ux * arrowLen - uy * arrowHalfW, end.y - uy * arrowLen + ux * arrowHalfW);
        ImVec2 right(end.x - ux * arrowLen + uy * arrowHalfW, end.y - uy * arrowLen - ux * arrowHalfW);
        draw->AddTriangleFilled(tip, left, right, col);

        // Подпись процентов рядом с серединой стрелки.
        char labelBuf[32];
        std::snprintf(labelBuf, sizeof(labelBuf), "%.1f%%", kv.value);
        ImVec2 textSize = ImGui::CalcTextSize(labelBuf);
        ImVec2 mid(
            start.x + (end.x - start.x) * 0.52f + px * 1.4f,
            start.y + (end.y - start.y) * 0.52f + py * 1.4f
        );
        ImVec2 boxMin(mid.x - textSize.x * 0.5f - 4.0f, mid.y - textSize.y * 0.5f - 2.0f);
        ImVec2 boxMax(mid.x + textSize.x * 0.5f + 4.0f, mid.y + textSize.y * 0.5f + 2.0f);
        draw->AddRectFilled(boxMin, boxMax, IM_COL32(18, 20, 26, 220), 4.0f);
        draw->AddText(ImVec2(boxMin.x + 4.0f, boxMin.y + 2.0f), col, labelBuf);
    }

    // 2. Рисуем узлы (города).
    for (size_t i = 0; i < n; ++i) {
        ImVec2 p = toScreen(i);
        double hLoad = network.getHubLoad(i);
        bool isSelected = (static_cast<int>(i) == selectedHubIdx);

        ImU32 fillCol = (hLoad > overloadThreshold)
            ? IM_COL32(120, 42, 46, 255)
            : IM_COL32(44, 62, 92, 255);
        ImU32 borderCol = isSelected
            ? IM_COL32(255, 255, 255, 255)
            : IM_COL32(120, 165, 235, 255);

        draw->AddCircleFilled(p, nodeRadius, fillCol, 32);
        draw->AddCircle(p, nodeRadius, borderCol, 32, isSelected ? 2.8f : 1.8f);

        char idBuf[16];
        std::snprintf(idBuf, sizeof(idBuf), "%zu", i);
        ImVec2 idSz = ImGui::CalcTextSize(idBuf);
        draw->AddText(ImVec2(p.x - idSz.x * 0.5f, p.y - idSz.y * 0.5f), IM_COL32(255, 255, 255, 255), idBuf);

        // Название города и нагрузка хаба под кружком.
        std::string caption = network.getHubName(i);
        if (hLoad > 1e-12) {
            char hb[32];
            std::snprintf(hb, sizeof(hb), " (%.1f)", hLoad);
            caption += hb;
        }
        ImVec2 capSz = ImGui::CalcTextSize(caption.c_str());
        ImVec2 capPos(p.x - capSz.x * 0.5f, p.y + nodeRadius + 5.0f);
        draw->AddRectFilled(
            ImVec2(capPos.x - 4.0f, capPos.y - 1.0f),
            ImVec2(capPos.x + capSz.x + 4.0f, capPos.y + capSz.y + 1.0f),
            IM_COL32(16, 18, 24, 210), 4.0f);
        draw->AddText(capPos, IM_COL32(235, 240, 248, 255), caption.c_str());
    }

    if (n == 0) {
        const char* emptyMsg = "Сеть пуста. Добавьте города на вкладке «Управление» или нажмите «Демо-сеть».";
        ImVec2 sz = ImGui::CalcTextSize(emptyMsg);
        draw->AddText(
            ImVec2(canvasPos.x + (canvasSize.x - sz.x) * 0.5f, canvasPos.y + (canvasSize.y - sz.y) * 0.5f),
            IM_COL32(160, 170, 185, 255), emptyMsg);
    }

    // Легенда в левом верхнем углу холста.
    draw->AddText(ImVec2(canvasPos.x + 10.0f, canvasPos.y + 8.0f), IM_COL32(111, 207, 151, 255), "Норма (<60%)");
    draw->AddText(ImVec2(canvasPos.x + 125.0f, canvasPos.y + 8.0f), IM_COL32(242, 201, 76, 255), "Средняя");
    draw->AddText(ImVec2(canvasPos.x + 210.0f, canvasPos.y + 8.0f), IM_COL32(235, 87, 87, 255), "Перегрузка (>порога)");

    draw->PopClipRect();
}

void GuiApp::renderControlsTab() {
    ImGui::Text("Добавить транспортный узел (город)");
    ImGui::SetNextItemWidth(260.0f);
    bool enterPressed = ImGui::InputText("##NewHub", newHubName, sizeof(newHubName), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button("Добавить узел") || enterPressed) {
        try {
            size_t id = network.addHub(std::string(newHubName));
            setStatus("Добавлен узел «" + std::string(newHubName) + "» (ID = " + std::to_string(id) + ").");
            newHubName[0] = '\0';
            resetNodeLayout();
        } catch (const std::exception& ex) {
            setStatus(std::string("Ошибка: ") + ex.what(), true);
        }
    }

    ImGui::Separator();
    ImGui::Text("Управление маршрутом (SparseMatrix)");

    hubCombo("Откуда", fromHubIdx, network);
    hubCombo("Куда", toHubIdx, network);

    if (network.getHubCount() > 0) {
        double cur = network.getRouteLoad(static_cast<size_t>(fromHubIdx), static_cast<size_t>(toHubIdx));
        ImGui::Text("Текущая загрузка выбранного маршрута: %.2f%%", cur);
    }

    ImGui::RadioButton("Задать напрямую (%)", &routeInputMode, 0);
    ImGui::SameLine();
    ImGui::RadioButton("По трафику (поток / проп. способн.)", &routeInputMode, 1);

    if (routeInputMode == 0) {
        ImGui::InputDouble("Загрузка (%)", &routeLoadInput, 5.0, 20.0, "%.2f");
    } else {
        ImGui::InputDouble("Текущий поток", &routeFlowInput, 10.0, 50.0, "%.2f");
        ImGui::InputDouble("Пропускная способность", &routeCapInput, 10.0, 50.0, "%.2f");
    }

    ImGui::BeginDisabled(network.getHubCount() == 0);
    if (ImGui::Button("Сохранить маршрут")) {
        try {
            size_t f = static_cast<size_t>(fromHubIdx);
            size_t t = static_cast<size_t>(toHubIdx);
            if (f == t) {
                throw InvalidArgumentException("Петля (from == to) запрещена для маршрута.");
            }
            if (routeInputMode == 0) {
                network.setRouteLoad(f, t, routeLoadInput);
                setStatus("Маршрут " + network.getHubName(f) + " -> " + network.getHubName(t) + " обновлён.");
            } else {
                double pct = network.setRouteByTraffic(f, t, routeFlowInput, routeCapInput);
                char buf[64];
                std::snprintf(buf, sizeof(buf), "%.2f%%", pct);
                setStatus("Маршрут " + network.getHubName(f) + " -> " + network.getHubName(t) + " установлен: " + buf);
            }
        } catch (const std::exception& ex) {
            setStatus(std::string("Ошибка: ") + ex.what(), true);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Закрыть маршрут (0%)")) {
        try {
            size_t f = static_cast<size_t>(fromHubIdx);
            size_t t = static_cast<size_t>(toHubIdx);
            network.closeRoute(f, t);
            setStatus("Маршрут " + network.getHubName(f) + " -> " + network.getHubName(t) + " закрыт и удалён из словаря.");
        } catch (const std::exception& ex) {
            setStatus(std::string("Ошибка: ") + ex.what(), true);
        }
    }
    ImGui::EndDisabled();

    ImGui::Separator();
    ImGui::Text("Список всех узлов (%zu):", network.getHubCount());
    if (ImGui::BeginTable("HubsList", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, 170.0f))) {
        ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 45.0f);
        ImGui::TableSetupColumn("Город");
        ImGui::TableSetupColumn("Нагрузка хаба", ImGuiTableColumnFlags_WidthFixed, 115.0f);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < network.getHubCount(); ++i) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%zu", i);
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%s", network.getHubName(i).c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%.2f", network.getHubLoad(i));
        }
        ImGui::EndTable();
    }
}

void GuiApp::renderMatrixTab() {
    ImGui::Text("Ненулевые элементы SparseMatrix (обход IDictionary::getIterator()):");
    ImGui::TextDisabled("Подсказка: переключите Hash <-> AVL сверху — в AVL строки упорядочены по (row, col).");

    int delRow = -1;
    int delCol = -1;

    if (ImGui::BeginTable("RoutesTable", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("(row, col)", ImGuiTableColumnFlags_WidthFixed, 80.0f);
        ImGui::TableSetupColumn("Откуда");
        ImGui::TableSetupColumn("Куда");
        ImGui::TableSetupColumn("Загрузка (%)", ImGuiTableColumnFlags_WidthFixed, 100.0f);
        ImGui::TableSetupColumn("Удалить", ImGuiTableColumnFlags_WidthFixed, 70.0f);
        ImGui::TableHeadersRow();

        auto it = network.getRouteMatrix().getIterator();
        int rowId = 0;
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("(%zu, %zu)", kv.key.row, kv.key.col);
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%s", network.getHubName(kv.key.row).c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%s", network.getHubName(kv.key.col).c_str());
            ImGui::TableSetColumnIndex(3);
            ImGui::TextColored(loadColorVec4(kv.value, overloadThreshold), "%.2f%%", kv.value);
            ImGui::TableSetColumnIndex(4);
            ImGui::PushID(rowId++);
            if (ImGui::SmallButton("×")) {
                delRow = static_cast<int>(kv.key.row);
                delCol = static_cast<int>(kv.key.col);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    if (delRow >= 0 && delCol >= 0) {
        network.closeRoute(static_cast<size_t>(delRow), static_cast<size_t>(delCol));
        setStatus("Маршрут (" + std::to_string(delRow) + ", " + std::to_string(delCol) + ") удалён.");
    }
}

void GuiApp::renderVectorTab() {
    ImGui::Text("Собственная нагрузка узлов (SparseVector)");
    hubCombo("Узел", selectedHubIdx, network);
    ImGui::InputDouble("Нагрузка узла", &hubLoadInput, 5.0, 20.0, "%.2f");

    ImGui::BeginDisabled(network.getHubCount() == 0);
    if (ImGui::Button("Задать нагрузку узла")) {
        try {
            size_t id = static_cast<size_t>(selectedHubIdx);
            network.setHubLoad(id, hubLoadInput);
            setStatus("Нагрузка узла «" + network.getHubName(id) + "» обновлена.");
        } catch (const std::exception& ex) {
            setStatus(std::string("Ошибка: ") + ex.what(), true);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Обнулить (удалить из вектора)")) {
        try {
            size_t id = static_cast<size_t>(selectedHubIdx);
            network.setHubLoad(id, 0.0);
            setStatus("Нагрузка узла «" + network.getHubName(id) + "» обнулена.");
        } catch (const std::exception& ex) {
            setStatus(std::string("Ошибка: ") + ex.what(), true);
        }
    }
    ImGui::EndDisabled();

    ImGui::Separator();
    ImGui::Text("Ненулевые узлы в SparseVector (плотность %.2f%%):", network.getHubLoadDensity() * 100.0);
    if (ImGui::BeginTable("HubVecTable", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, 125.0f))) {
        ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 45.0f);
        ImGui::TableSetupColumn("Город");
        ImGui::TableSetupColumn("Нагрузка", ImGuiTableColumnFlags_WidthFixed, 100.0f);
        ImGui::TableHeadersRow();
        auto vit = network.getHubVector().getIterator();
        while (vit->hasNext()) {
            vit->next();
            const auto& kv = vit->getCurrentItem();
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%zu", kv.key);
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%s", network.getHubName(kv.key).c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%.2f", kv.value);
        }
        ImGui::EndTable();
    }

    if (network.getHubCount() > 0) {
        size_t id = static_cast<size_t>(selectedHubIdx);
        SparseVector<double> outbound = network.getOutboundRoutes(id);
        SparseVector<double> inbound = network.getInboundRoutes(id);
        double weighted = network.computeHubWeightedMetric(outbound);

        ImGui::Separator();
        ImGui::Text("Срезы матрицы для «%s»:", network.getHubName(id).c_str());
        ImGui::Text("Исходящих: %zu | Входящих: %zu | dotProduct(hubLoads, outbound): %.2f",
                    outbound.getNonZeroCount(), inbound.getNonZeroCount(), weighted);

        if (ImGui::BeginTable("SlicesTable", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, 140.0f))) {
            ImGui::TableSetupColumn("Тип", ImGuiTableColumnFlags_WidthFixed, 95.0f);
            ImGui::TableSetupColumn("Смежный город");
            ImGui::TableSetupColumn("Загрузка (%)", ImGuiTableColumnFlags_WidthFixed, 100.0f);
            ImGui::TableHeadersRow();

            auto outIt = outbound.getIterator();
            while (outIt->hasNext()) {
                outIt->next();
                const auto& kv = outIt->getCurrentItem();
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::Text("Исходящий");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s", network.getHubName(kv.key).c_str());
                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%.2f%%", kv.value);
            }
            auto inIt = inbound.getIterator();
            while (inIt->hasNext()) {
                inIt->next();
                const auto& kv = inIt->getCurrentItem();
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::Text("Входящий");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s", network.getHubName(kv.key).c_str());
                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%.2f%%", kv.value);
            }
            ImGui::EndTable();
        }
    }
}

void GuiApp::renderAnalyticsTab() {
    RoutePeakInfo peak = network.getMostLoadedRoute();

    ImGui::Text("Агрегация (reduce):");
    ImGui::BulletText("Суммарная загрузка маршрутов: %.2f%%", network.getTotalRouteLoad());
    ImGui::BulletText("Средняя по активным маршрутам: %.2f%%", network.getAverageActiveRouteLoad());
    ImGui::BulletText("Суммарная нагрузка узлов (вектор): %.2f", network.getTotalHubLoad());
    if (peak.found) {
        ImGui::BulletText("Пиковый маршрут: %s -> %s (%.2f%%)",
                          network.getHubName(peak.fromId).c_str(),
                          network.getHubName(peak.toId).c_str(),
                          peak.loadPercent);
    } else {
        ImGui::BulletText("Пиковый маршрут: нет активных маршрутов");
    }

    ImGui::Separator();
    ImGui::Text("Фильтрация перегруженных маршрутов (where):");
    float thrF = static_cast<float>(overloadThreshold);
    if (ImGui::SliderFloat("Порог перегрузки (%)", &thrF, 0.0f, 150.0f, "%.1f%%")) {
        overloadThreshold = static_cast<double>(thrF);
    }

    SparseMatrix<double> overloaded = network.getOverloadedRoutes(overloadThreshold);
    ImGui::Text("Найдено перегруженных маршрутов: %zu", overloaded.getNonZeroCount());
    if (ImGui::BeginTable("OverloadedTable", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, 140.0f))) {
        ImGui::TableSetupColumn("Откуда");
        ImGui::TableSetupColumn("Куда");
        ImGui::TableSetupColumn("Загрузка (%)", ImGuiTableColumnFlags_WidthFixed, 100.0f);
        ImGui::TableHeadersRow();
        auto it = overloaded.getIterator();
        while (it->hasNext()) {
            it->next();
            const auto& kv = it->getCurrentItem();
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%s", network.getHubName(kv.key.row).c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%s", network.getHubName(kv.key.col).c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::TextColored(ImVec4(0.92f, 0.34f, 0.34f, 1.0f), "%.2f%%", kv.value);
        }
        ImGui::EndTable();
    }

    ImGui::Separator();
    ImGui::Text("Масштабирование трафика (scale / map):");
    float mulF = static_cast<float>(scaleMultiplier);
    if (ImGui::SliderFloat("Коэффициент", &mulF, 0.0f, 2.5f, "%.2fx")) {
        scaleMultiplier = static_cast<double>(mulF);
    }
    if (ImGui::Button("Применить коэффициент к сети")) {
        try {
            network.applyLoadMultiplier(scaleMultiplier);
            setStatus("Загрузки всех маршрутов умножены на коэффициент.");
        } catch (const std::exception& ex) {
            setStatus(std::string("Ошибка: ") + ex.what(), true);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Показать прогноз на графе")) {
        graphViewMode = 3;
        setStatus("Граф переключён в режим прогноза (scale).");
    }
}

void GuiApp::renderTestsTab() {
    if (ImGui::Button("Запустить тесты")) {
        try {
            CoutCaptureGuard guard;
            auto summary = runAllTests();
            logOutput = guard.buffer.str();
            if (summary.failed == 0) {
                setStatus("Все тесты пройдены успешно!");
            } else {
                setStatus("Обнаружены проваленные тесты: " + std::to_string(summary.failed), true);
            }
        } catch (const std::exception& ex) {
            setStatus(std::string("Ошибка при запуске тестов: ") + ex.what(), true);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Запустить бенчмарки (CSV)")) {
        try {
            CoutCaptureGuard guard;
            runAllBenchmarks();
            logOutput = guard.buffer.str();
            setStatus("Бенчмарки завершены, CSV сохранены в data/.");
        } catch (const std::exception& ex) {
            setStatus(std::string("Ошибка бенчмарков: ") + ex.what(), true);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Графики (Python)")) {
        if (!std::filesystem::exists("data/dict_benchmarks.csv") ||
            !std::filesystem::exists("data/sparse_benchmarks.csv")) {
            CoutCaptureGuard guard;
            runAllBenchmarks();
            logOutput = guard.buffer.str();
        }
        int code = std::system("start \"\" py scripts/plot_benchmarks.py");
        if (code != 0) {
            code = std::system("start \"\" python scripts/plot_benchmarks.py");
        }
        if (code == 0) {
            setStatus("Скрипт построения графиков запущен в отдельном окне.");
        } else {
            setStatus("Не удалось запустить scripts/plot_benchmarks.py.", true);
        }
    }

    ImGui::Separator();
    ImGui::Text("Вывод консоли:");
    ImGui::BeginChild("LogBox", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar);
    if (logOutput.empty()) {
        ImGui::TextDisabled("Нажмите кнопку выше, чтобы запустить тесты или бенчмарки.");
    } else {
        ImGui::TextUnformatted(logOutput.c_str());
    }
    ImGui::EndChild();
}

void GuiApp::renderUI() {
    syncUiState();

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);

    ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("Lab2Main", nullptr, flags);

    renderTopBar();

    float statusBarHeight = 32.0f;
    float contentHeight = ImGui::GetContentRegionAvail().y - statusBarHeight;
    if (contentHeight < 200.0f) contentHeight = 200.0f;
    float leftWidth = ImGui::GetContentRegionAvail().x * 0.52f;

    ImGui::BeginChild("LeftGraphPane", ImVec2(leftWidth, contentHeight), false);
    renderGraphPanel();
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("RightTabsPane", ImVec2(0, contentHeight), true);
    if (ImGui::BeginTabBar("MainTabs")) {
        if (ImGui::BeginTabItem("Управление")) {
            renderControlsTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Матрица")) {
            renderMatrixTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Вектор узлов")) {
            renderVectorTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Аналитика")) {
            renderAnalyticsTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Тесты и бенчмарки")) {
            renderTestsTab();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::EndChild();

    ImGui::Separator();
    ImVec4 stColor = statusIsError ? ImVec4(0.95f, 0.35f, 0.35f, 1.0f) : ImVec4(0.45f, 0.85f, 0.60f, 1.0f);
    ImGui::TextColored(stColor, "Статус: %s", statusText.c_str());

    ImGui::End();
}

int GuiApp::run() {
    ImGui_ImplWin32_EnableDpiAwareness();

    WNDCLASSEXW wc = {
        sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L,
        GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr,
        L"Lab2TransportGuiClass", nullptr
    };
    ::RegisterClassExW(&wc);

    HWND hwnd = ::CreateWindowW(
        wc.lpszClassName,
        L"ЛР-2: Транспортная сеть (AVL / Hash)",
        WS_OVERLAPPEDWINDOW,
        80, 60, 1360, 820,
        nullptr, nullptr, wc.hInstance, nullptr);

    if (!CreateDeviceD3D(hwnd)) {
        CleanupDeviceD3D();
        ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    ::ShowWindow(hwnd, SW_SHOWDEFAULT);
    ::UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.FrameRounding = 4.0f;
    style.ChildRounding = 5.0f;
    style.TabRounding = 4.0f;

    loadCyrillicFont(io);

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    const float clearColor[4] = {0.10f, 0.11f, 0.14f, 1.00f};

    bool done = false;
    while (!done) {
        MSG msg;
        while (::PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) {
                done = true;
            }
        }
        if (done) {
            break;
        }

        if (g_ResizeWidth != 0 && g_ResizeHeight != 0) {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, g_ResizeWidth, g_ResizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            g_ResizeWidth = g_ResizeHeight = 0;
            CreateRenderTarget();
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        renderUI();

        ImGui::Render();
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clearColor);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        g_pSwapChain->Present(1, 0);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    ::DestroyWindow(hwnd);
    ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
