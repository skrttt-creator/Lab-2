#include <iostream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

#include "testing/Benchmarks.hpp"
#include "testing/Tests.hpp"
#include "ui/MenuUI.hpp"

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    if (argc > 1) {
        std::string arg = argv[1];
        if (arg == "--test") {
            TestSummary res = runAllTests();
            return res.failed == 0 ? 0 : 1;
        }
        if (arg == "--bench") {
            runAllBenchmarks();
            return 0;
        }
        if (arg == "--all") {
            TestSummary res = runAllTests();
            runAllBenchmarks();
            return res.failed == 0 ? 0 : 1;
        }
        std::cout << "Использование:\n"
                  << "  " << argv[0] << "          - интерактивное меню\n"
                  << "  " << argv[0] << " --test   - запуск всех тестов\n"
                  << "  " << argv[0] << " --bench  - запуск всех бенчмарков (CSV в data/)\n"
                  << "  " << argv[0] << " --all    - тесты + бенчмарки\n";
        return 0;
    }

    MenuUI ui;
    ui.run();
    return 0;
}
