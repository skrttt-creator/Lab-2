#pragma once

#include <string>
#include "app/TransportNetwork.hpp"

class MenuUI {
private:
    TransportNetwork network;

    static std::string readLine(const std::string& prompt);
    static int readInt(const std::string& prompt);
    static double readDouble(const std::string& prompt);
    size_t readHubId(const std::string& prompt) const;

    void switchEngine();
    void showNetworkOverview() const;
    void handleAddHub();
    void handleSetRouteDirect();
    void handleSetRouteByTraffic();
    void handleCloseRoute();
    void handleQueryRoute() const;
    void handleHubVectorMenu();
    void handleMatrixAnalyticsMenu();

    void handlePlotBenchmarks();


    void printMatrixEntries(const SparseMatrix<double>& matrix, const std::string& title) const;
    void printVectorEntries(const SparseVector<double>& vec, const std::string& title) const;

public:
    MenuUI();
    void run();
};
