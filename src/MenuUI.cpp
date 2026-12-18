#include "ui/MenuUI.hpp"

#include <cstdlib>
#include <filesystem>

#include <cctype>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include "core/Exceptions.hpp"
#include "testing/Benchmarks.hpp"
#include "testing/Tests.hpp"

namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

bool tryParseSizeT(const std::string& str, size_t& outValue) {
    if (str.empty()) {
        return false;
    }
    for (unsigned char ch : str) {
        if (!std::isdigit(ch)) {
            return false;
        }
    }
    try {
        size_t pos = 0;
        unsigned long long parsed = std::stoull(str, &pos);
        if (pos != str.size()) {
            return false;
        }
        outValue = static_cast<size_t>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

}  // namespace

MenuUI::MenuUI() : network(StorageEngine::Hash) {
    network.loadDemoNetwork();
}

std::string MenuUI::readLine(const std::string& prompt) {
    std::cout << prompt;
    std::string line;
    if (!std::getline(std::cin, line)) {
        throw InvalidOperationException("Ввод завершён (EOF)");
    }
    return trim(line);
}

int MenuUI::readInt(const std::string& prompt) {
    while (true) {
        std::string line = readLine(prompt);
        try {
            size_t pos = 0;
            int value = std::stoi(line, &pos);
            if (pos == line.size()) {
                return value;
            }
        } catch (...) {
        }
        std::cout << "Ошибка ввода: введите целое число.\n";
    }
}

double MenuUI::readDouble(const std::string& prompt) {
    while (true) {
        std::string line = readLine(prompt);
        // Поддержка запятой как десятичного разделителя
        for (char& ch : line) {
            if (ch == ',') {
                ch = '.';
            }
        }
        try {
            size_t pos = 0;
            double value = std::stod(line, &pos);
            if (pos == line.size()) {
                return value;
            }
        } catch (...) {
        }
        std::cout << "Ошибка ввода: введите вещественное число.\n";
    }
}

size_t MenuUI::readHubId(const std::string& prompt) const {
    if (network.getHubCount() == 0) {
        throw EmptyCollectionException("В сети пока нет ни одного узла");
    }

    std::cout << "Доступные узлы: ";
    for (size_t i = 0; i < network.getHubCount(); ++i) {
        std::cout << "[" << i << "] " << network.getHubName(i);
        if (i + 1 < network.getHubCount()) {
            std::cout << ", ";
        }
    }
    std::cout << "\n";

    std::string input = readLine(prompt);
    size_t parsedId = 0;
    if (tryParseSizeT(input, parsedId)) {
        if (parsedId >= network.getHubCount()) {
            throw IndexOutOfRangeException("Узла с таким ID не существует");
        }
        return parsedId;
    }
    return network.getHubId(input);
}

void MenuUI::switchEngine() {
    StorageEngine nextEngine = (network.getEngine() == StorageEngine::Hash)
                                   ? StorageEngine::AVL
                                   : StorageEngine::Hash;

    TransportNetwork migrated(nextEngine, 0);
    for (size_t i = 0; i < network.getHubCount(); ++i) {
        migrated.addHub(network.getHubName(i));
    }

    auto matIt = network.getRouteMatrix().getIterator();
    while (matIt->hasNext()) {
        matIt->next();
        const auto& kv = matIt->getCurrentItem();
        migrated.setRouteLoad(kv.key.row, kv.key.col, kv.value);
    }

    auto vecIt = network.getHubVector().getIterator();
    while (vecIt->hasNext()) {
        vecIt->next();
        const auto& kv = vecIt->getCurrentItem();
        migrated.setHubLoad(kv.key, kv.value);
    }

    network = std::move(migrated);
    std::cout << "Движок хранения переключён на: " << network.getEngineName()
              << " (все данные перенесены).\n";
}

void MenuUI::printMatrixEntries(const SparseMatrix<double>& matrix, const std::string& title) const {
    std::cout << "\n--- " << title << " ---\n";
    std::cout << "Размерность: " << matrix.getRows() << "x" << matrix.getCols()
              << " | Ненулевых маршрутов: " << matrix.getNonZeroCount()
              << " | Плотность: " << std::fixed << std::setprecision(2)
              << (matrix.getDensity() * 100.0) << "%\n";

    if (matrix.getNonZeroCount() == 0) {
        std::cout << "  (нет ненулевых маршрутов)\n";
        return;
    }

    auto it = matrix.getIterator();
    while (it->hasNext()) {
        it->next();
        const auto& kv = it->getCurrentItem();
        std::string fromName = (kv.key.row < network.getHubCount())
                                   ? network.getHubName(kv.key.row)
                                   : ("Hub_" + std::to_string(kv.key.row));
        std::string toName = (kv.key.col < network.getHubCount())
                                 ? network.getHubName(kv.key.col)
                                 : ("Hub_" + std::to_string(kv.key.col));

        std::cout << "  (" << kv.key.row << ", " << kv.key.col << ") "
                  << fromName << " -> " << toName << " : "
                  << std::fixed << std::setprecision(1) << kv.value << "%";
        if (kv.value > 100.0) {
            std::cout << " [ПЕРЕГРУЗКА]";
        }
        std::cout << "\n";
    }
}

void MenuUI::printVectorEntries(const SparseVector<double>& vec, const std::string& title) const {
    std::cout << "\n--- " << title << " ---\n";
    std::cout << "Длина: " << vec.getSize()
              << " | Ненулевых записей: " << vec.getNonZeroCount()
              << " | Плотность: " << std::fixed << std::setprecision(2)
              << (vec.getDensity() * 100.0) << "%\n";

    if (vec.getNonZeroCount() == 0) {
        std::cout << "  (все значения равны 0)\n";
        return;
    }

    auto it = vec.getIterator();
    while (it->hasNext()) {
        it->next();
        const auto& kv = it->getCurrentItem();
        std::string name = (kv.key < network.getHubCount())
                               ? network.getHubName(kv.key)
                               : ("Hub_" + std::to_string(kv.key));
        std::cout << "  [" << kv.key << "] " << name << " : "
                  << std::fixed << std::setprecision(1) << kv.value << "%\n";
    }
}

void MenuUI::showNetworkOverview() const {
    std::cout << "\n========================================\n";
    std::cout << "  Состояние транспортной сети\n";
    std::cout << "========================================\n";
    std::cout << "Активный словарь: " << network.getEngineName() << "\n";
    std::cout << "Количество узлов: " << network.getHubCount() << "\n";
    for (size_t i = 0; i < network.getHubCount(); ++i) {
        std::cout << "  [" << i << "] " << network.getHubName(i) << "\n";
    }

    printMatrixEntries(network.getRouteMatrix(), "Активные маршруты (SparseMatrix)");
    printVectorEntries(network.getHubVector(), "Нагрузка на узлах/складах (SparseVector)");
}

void MenuUI::handleAddHub() {
    std::string name = readLine("Введите название нового узла (города/хаба): ");
    size_t id = network.addHub(name);
    std::cout << "Добавлен узел [" << id << "] \"" << name << "\".\n";
}

void MenuUI::handleSetRouteDirect() {
    size_t from = readHubId("Откуда (ID или название): ");
    size_t to = readHubId("Куда (ID или название): ");
    double load = readDouble("Загруженность в % (0 — удалить маршрут): ");
    network.setRouteLoad(from, to, load);
    if (load <= 1e-12) {
        std::cout << "Загруженность обнулена — маршрут удалён из словаря.\n";
    } else {
        std::cout << "Установлено: " << network.getHubName(from) << " -> "
                  << network.getHubName(to) << " = " << std::fixed
                  << std::setprecision(1) << load << "%.\n";
    }
}

void MenuUI::handleSetRouteByTraffic() {
    size_t from = readHubId("Откуда (ID или название): ");
    size_t to = readHubId("Куда (ID или название): ");
    double flow = readDouble("Текущий поток (машин/рейсов в час, >= 0): ");
    double cap = readDouble("Пропускная способность участка (> 0): ");
    double percent = network.setRouteByTraffic(from, to, flow, cap);
    std::cout << "Расчёт: (" << flow << " / " << cap << ") * 100% = "
              << std::fixed << std::setprecision(1) << percent << "%.\n";
    if (percent <= 1e-12) {
        std::cout << "Поток равен 0 — запись удалена из разреженной матрицы.\n";
    }
}

void MenuUI::handleCloseRoute() {
    size_t from = readHubId("Откуда (ID или название): ");
    size_t to = readHubId("Куда (ID или название): ");
    network.closeRoute(from, to);
    std::cout << "Маршрут " << network.getHubName(from) << " -> "
              << network.getHubName(to) << " закрыт (удалён из словаря).\n";
}

void MenuUI::handleQueryRoute() const {
    size_t from = readHubId("Откуда (ID или название): ");
    size_t to = readHubId("Куда (ID или название): ");
    double load = network.getRouteLoad(from, to);
    std::cout << "Маршрут " << network.getHubName(from) << " -> "
              << network.getHubName(to) << ": ";
    if (load <= 1e-12) {
        std::cout << "0% (прямой маршрут отсутствует / не хранится в словаре).\n";
    } else {
        std::cout << std::fixed << std::setprecision(1) << load << "%.\n";
    }
}

void MenuUI::handleHubVectorMenu() {
    std::cout << "\n--- Операции с разреженным вектором (SparseVector) ---\n";
    std::cout << "  1. Задать нагрузку узла (0 — удалить из вектора)\n";
    std::cout << "  2. Получить исходящие маршруты узла (срез строки матрицы)\n";
    std::cout << "  3. Получить входящие маршруты узла (срез столбца матрицы)\n";
    std::cout << "  4. Найти перегруженные узлы (where > порог)\n";
    std::cout << "  5. Скалярное произведение (dotProduct): оценка затрат по тарифам узлов\n";
    std::cout << "  0. Назад\n";

    int choice = readInt("Выбор: ");
    switch (choice) {
        case 1: {
            size_t id = readHubId("Узел (ID или название): ");
            double val = readDouble("Нагрузка узла в % (0 — удалить): ");
            network.setHubLoad(id, val);
            std::cout << "Нагрузка узла \"" << network.getHubName(id) << "\" обновлена.\n";
            break;
        }
        case 2: {
            size_t id = readHubId("Узел (ID или название): ");
            SparseVector<double> outVec = network.getOutboundRoutes(id);
            printVectorEntries(outVec, "Исходящие маршруты из: " + network.getHubName(id));
            break;
        }
        case 3: {
            size_t id = readHubId("Узел (ID или название): ");
            SparseVector<double> inVec = network.getInboundRoutes(id);
            printVectorEntries(inVec, "Входящие маршруты в: " + network.getHubName(id));
            break;
        }
        case 4: {
            double threshold = readDouble("Порог нагрузки узла (%): ");
            SparseVector<double> filtered = network.getOverloadedHubs(threshold);
            printVectorEntries(filtered, "Узлы с нагрузкой > " + std::to_string(threshold) + "%");
            break;
        }
        case 5: {
            if (network.getHubCount() == 0) {
                std::cout << "Нет узлов для расчёта.\n";
                break;
            }
            // Строим второй разреженный вектор весов/приоритетов для демонстрации dotProduct
            SparseVector<double> weights(network.getHubCount(),
                                         TransportNetwork::createVectorDictionary(network.getEngine()));
            std::cout << "Введите тариф/вес для каждого ненулевого узла (введите -1 для завершения):\n";
            while (true) {
                int raw = readInt("  ID узла (-1 для расчёта): ");
                if (raw < 0) {
                    break;
                }
                size_t id = static_cast<size_t>(raw);
                double w = readDouble("  Коэффициент (тариф) для \"" + network.getHubName(id) + "\": ");
                weights.set(id, w);
            }
            double score = network.computeHubWeightedMetric(weights);
            std::cout << "Результат скалярного произведения (hubLoads * weights) = "
                      << std::fixed << std::setprecision(2) << score << "\n";
            break;
        }
        case 0:
        default:
            break;
    }
}

void MenuUI::handleMatrixAnalyticsMenu() {
    std::cout << "\n--- Аналитика сети (SparseMatrix: where / map / reduce / transpose / add) ---\n";
    std::cout << "  1. Найти перегруженные маршруты (where > порог %)\n";
    std::cout << "  2. Моделирование часа пик (map / scale * множитель)\n";
    std::cout << "  3. Сводная статистика по сети (reduce: сумма, среднее, пик)\n";
    std::cout << "  4. Развернуть направления маршрутов (transpose)\n";
    std::cout << "  5. Объединить с резервной сетью второго перевозчика (add)\n";
    std::cout << "  0. Назад\n";

    int choice = readInt("Выбор: ");
    switch (choice) {
        case 1: {
            double threshold = readDouble("Порог загруженности (%): ");
            SparseMatrix<double> over = network.getOverloadedRoutes(threshold);
            printMatrixEntries(over, "Перегруженные маршруты (> " + std::to_string(threshold) + "%)");
            break;
        }
        case 2: {
            double mult = readDouble("Множитель нагрузки (например, 1.2 для +20%): ");
            SparseMatrix<double> simulated = network.simulateLoadChange(mult);
            printMatrixEntries(simulated, "Прогноз загруженности (x" + std::to_string(mult) + ")");
            std::string apply = readLine("Применить прогноз к основной сети? (y/n): ");
            if (apply == "y" || apply == "Y" || apply == "д" || apply == "Д") {
                network.applyLoadMultiplier(mult);
                std::cout << "Прогноз применён к основной сети.\n";
            }
            break;
        }
        case 3: {
            std::cout << "\n--- Сводная статистика (reduce) ---\n";
            std::cout << "Активных маршрутов: " << network.getActiveRouteCount() << "\n";
            std::cout << "Суммарная загруженность маршрутов: " << std::fixed
                      << std::setprecision(1) << network.getTotalRouteLoad() << "%\n";
            std::cout << "Средняя загруженность активного маршрута: " << std::fixed
                      << std::setprecision(1) << network.getAverageActiveRouteLoad() << "%\n";
            std::cout << "Суммарная нагрузка на узлах (SparseVector::reduce): " << std::fixed
                      << std::setprecision(1) << network.getTotalHubLoad() << "%\n";
            RoutePeakInfo peak = network.getMostLoadedRoute();
            if (peak.found) {
                std::cout << "Самый загруженный участок: "
                          << network.getHubName(peak.fromId) << " -> "
                          << network.getHubName(peak.toId) << " ("
                          << std::fixed << std::setprecision(1) << peak.loadPercent << "%)\n";
            }
            break;
        }
        case 4: {
            SparseMatrix<double> rev = network.getReversedRoutes();
            printMatrixEntries(rev, "Обратная логистика (transpose)");
            break;
        }
        case 5: {
            if (network.getHubCount() < 2) {
                std::cout << "Нужно минимум 2 узла для объединения сетей.\n";
                break;
            }
            // Создаём вторую сеть с теми же узлами и парой тестовых маршрутов
            TransportNetwork extra(network.getEngine(), 0);
            for (size_t i = 0; i < network.getHubCount(); ++i) {
                extra.addHub(network.getHubName(i));
            }
            extra.setRouteLoad(0, 1, 15.0);
            extra.setRouteLoad(network.getHubCount() - 1, 0, 35.0);
            extra.setHubLoad(0, 10.0);

            TransportNetwork combined = network.combineWith(extra);
            printMatrixEntries(extra.getRouteMatrix(), "Добавляемая сеть второго перевозчика");
            printMatrixEntries(combined.getRouteMatrix(), "Объединённая сеть (add)");
            break;
        }
        case 0:
        default:
            break;
    }
}


void MenuUI::handlePlotBenchmarks() {
    if (!std::filesystem::exists("data/dict_benchmarks.csv") ||
        !std::filesystem::exists("data/sparse_benchmarks.csv")) {
        std::cout << "CSV-файлы бенчмарков не найдены — запускаю замеры...\n";
        runAllBenchmarks();
    }

    std::cout << "Запуск скрипта построения графиков (закройте окна графиков для возврата в меню)...\n";
#ifdef _WIN32
    int code = std::system("py scripts/plot_benchmarks.py");
    if (code != 0) {
        code = std::system("python scripts/plot_benchmarks.py");
    }
#else
    int code = std::system("python3 scripts/plot_benchmarks.py");
#endif

    if (code != 0) {
        std::cout << "[Ошибка] Не удалось запустить scripts/plot_benchmarks.py (код " << code << ").\n";
    }
}


void MenuUI::run() {
    while (true) {
        std::cout << "\n=============================================\n";
        std::cout << "  ЛР-2: Анализ загруженности транспортной сети\n";
        std::cout << "  Движок: " << network.getEngineName()
                  << " | Узлов: " << network.getHubCount()
                  << " | Маршрутов: " << network.getActiveRouteCount() << "\n";
        std::cout << "=============================================\n";
        std::cout << "  1. Показать состояние сети (матрица + вектор)\n";
        std::cout << "  2. Переключить словарь (AVLDictionary <-> HashDictionary)\n";
        std::cout << "  3. Загрузить демо-сеть (5 городов)\n";
        std::cout << "  4. Добавить узел (город/хаб)\n";
        std::cout << "  5. Задать загруженность маршрута напрямую (%)\n";
        std::cout << "  6. Задать маршрут по трафику (поток / пропускная способность)\n";
        std::cout << "  7. Закрыть маршрут (обнулить и удалить)\n";
        std::cout << "  8. Проверить загруженность маршрута (get)\n";
        std::cout << "  9. Операции с разреженным вектором (SparseVector)\n";
        std::cout << " 10. Аналитика сети (where / map / reduce / transpose / add)\n";
        std::cout << " 11. Запустить модульные и кросс-тесты\n";
        std::cout << " 12. Запустить бенчмарки и сохранить CSV\n";
        std::cout << " 13. Построить и показать графики бенчмарков\n";
        std::cout << "  0. Выход\n";

        try {
            int choice = readInt("\nВыберите пункт: ");
            switch (choice) {
                case 1:  showNetworkOverview(); break;
                case 2:  switchEngine(); break;
                case 3:
                    network.loadDemoNetwork();
                    std::cout << "Демонстрационная сеть (5 городов) загружена.\n";
                    break;
                case 4:  handleAddHub(); break;
                case 5:  handleSetRouteDirect(); break;
                case 6:  handleSetRouteByTraffic(); break;
                case 7:  handleCloseRoute(); break;
                case 8:  handleQueryRoute(); break;
                case 9:  handleHubVectorMenu(); break;
                case 10: handleMatrixAnalyticsMenu(); break;
                case 11: runAllTests(); break;
                case 12: runAllBenchmarks(); break;
                case 13: handlePlotBenchmarks(); break;
                case 0:
                    std::cout << "Завершение работы.\n";
                    return;
                default:
                    std::cout << "Неизвестный пункт меню.\n";
                    break;
            }
        } catch (const InvalidOperationException& ex) {
            std::string msg = ex.what();
            if (msg.find("EOF") != std::string::npos) {
                std::cout << "\nЗавершение работы.\n";
                return;
            }
            std::cout << "[Ошибка операции] " << msg << "\n";
        } catch (const std::exception& ex) {
            std::cout << "[Ошибка] " << ex.what() << "\n";
        }
    }
}
