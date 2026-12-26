#include <iostream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

#include "../include/ui/GuiApp.hpp"

#include "testing/Benchmarks.hpp"
#include "testing/Tests.hpp"
#include "ui/MenuUI.hpp"

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    try {

            if (argc > 1) {
            std::string arg = argv[1];

            if (arg == "--cli") {
                MenuUI ui;
                ui.run();
                return 0;
            }
            if (arg == "--test") {
                return runAllTests().failed == 0 ? 0 : 1;
            }
            if (arg == "--bench") {
                runAllBenchmarks();
                return 0;
            }
            if (arg == "--all") {
                bool ok = (runAllTests().failed == 0);
                runAllBenchmarks();
                return ok ? 0 : 1;
            }

            std::cout << "Использование:\n"
                      << "  lab2          — запуск оконного интерфейса (Dear ImGui)\n"
                      << "  lab2 --cli    — запуск консольного меню\n"
                      << "  lab2 --test   — запуск модульных и кросс-тестов\n"
                      << "  lab2 --bench  — запуск бенчмарков и экспорт CSV\n"
                      << "  lab2 --all    — запуск тестов и бенчмарков\n";
            return 1;
        }

        GuiApp app;
        return app.run();
    } catch (const std::exception& ex) {
        std::cerr << "[Критическая ошибка] " << ex.what() << "\n";
        return 1;
    }
}