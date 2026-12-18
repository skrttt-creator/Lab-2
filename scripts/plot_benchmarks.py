import csv
import os
import sys
import matplotlib.pyplot as plt


def plot_dictionary_benchmarks(csv_path: str, out_path: str) -> None:
    if not os.path.exists(csv_path):
        print(f"Файл не найден: {csv_path}")
        return

    data = {}
    with open(csv_path, mode="r", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        for row in reader:
            order = row["Order"]
            engine = row["Engine"]
            key = (order, engine)
            if key not in data:
                data[key] = {"N": [], "Ins": [], "Search": [], "Iter": [], "Del": []}
            data[key]["N"].append(int(row["Size"]))
            data[key]["Ins"].append(float(row["InsertPerOp_ns"]))
            data[key]["Search"].append(float(row["SearchPerOp_ns"]))
            data[key]["Iter"].append(float(row["Iterate_ms"]))
            data[key]["Del"].append(float(row["RemovePerOp_ns"]))

    orders = ["Sorted", "Reverse", "Random"]
    metrics = [
        ("Ins", "Вставка (нс / оп.)"),
        ("Search", "Поиск (нс / оп.)"),
        ("Del", "Удаление (нс / оп.)"),
        ("Iter", "Полный обход итератором (мс)"),
    ]

    fig, axes = plt.subplots(2, 2, figsize=(14, 9))
    fig.suptitle("Сравнение AVLDictionary и HashDictionary (3 порядка ключей)", fontsize=14)

    styles = {
        ("Sorted", "AVL"):   ("o-",  "#1f77b4", "AVL (Sorted)"),
        ("Reverse", "AVL"):  ("s--", "#17becf", "AVL (Reverse)"),
        ("Random", "AVL"):   ("^-.", "#2ca02c", "AVL (Random)"),
        ("Sorted", "Hash"):  ("o-",  "#d62728", "Hash (Sorted)"),
        ("Reverse", "Hash"): ("s--", "#ff7f0e", "Hash (Reverse)"),
        ("Random", "Hash"):  ("^-.", "#9467bd", "Hash (Random)"),
    }

    for ax, (metric_key, ylabel) in zip(axes.flat, metrics):
        for order in orders:
            for engine in ("AVL", "Hash"):
                entry = data.get((order, engine))
                if not entry:
                    continue
                fmt, color, label = styles[(order, engine)]
                ax.plot(entry["N"], entry[metric_key], fmt, color=color, linewidth=1.8, markersize=5, label=label)
        ax.set_title(ylabel)
        ax.set_xlabel("Количество элементов (N)")
        ax.set_ylabel(ylabel)
        ax.grid(True, linestyle="--", alpha=0.5)
        ax.legend(fontsize=8, ncol=2)

    plt.tight_layout()
    plt.savefig(out_path, dpi=150)
    print(f"График словарей сохранён: {out_path}")


def plot_sparse_benchmarks(csv_path: str, out_path: str) -> None:
    if not os.path.exists(csv_path):
        print(f"Файл не найден: {csv_path}")
        return

    data = {}
    with open(csv_path, mode="r", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        for row in reader:
            engine = row["Engine"]
            if engine not in data:
                data[engine] = {"NNZ": [], "Pop": [], "Get": [], "Where": [], "Map": [], "Red": [], "Add": []}
            data[engine]["NNZ"].append(int(row["NonZeros"]))
            data[engine]["Pop"].append(float(row["Populate_ms"]))
            data[engine]["Get"].append(float(row["Query_ns"]))
            data[engine]["Where"].append(float(row["Where_ms"]))
            data[engine]["Map"].append(float(row["Map_ms"]))
            data[engine]["Red"].append(float(row["Reduce_ms"]))
            data[engine]["Add"].append(float(row["Add_ms"]))

    metrics = [
        ("Pop", "Заполнение сети (мс)"),
        ("Get", "Запрос маршрута get (нс / оп.)"),
        ("Where", "Фильтрация where > 80% (мс)"),
        ("Add", "Объединение двух сетей add (мс)"),
    ]

    fig, axes = plt.subplots(2, 2, figsize=(13, 8))
    fig.suptitle("Разреженная матрица транспортной сети (10000 x 10000): AVL vs Hash", fontsize=14)

    for ax, (metric_key, ylabel) in zip(axes.flat, metrics):
        for engine, fmt, color in (("AVL", "o-", "#1f77b4"), ("Hash", "s-", "#d62728")):
            entry = data.get(engine)
            if not entry:
                continue
            ax.plot(entry["NNZ"], entry[metric_key], fmt, color=color, linewidth=2, label=f"{engine}Dictionary")
        ax.set_title(ylabel)
        ax.set_xlabel("Число активных маршрутов (ненулевых ячеек)")
        ax.set_ylabel(ylabel)
        ax.grid(True, linestyle="--", alpha=0.5)
        ax.legend()

    plt.tight_layout()
    plt.savefig(out_path, dpi=150)
    print(f"График разреженных матриц сохранён: {out_path}")


def main() -> None:
    dict_csv = os.path.join("data", "dict_benchmarks.csv")
    sparse_csv = os.path.join("data", "sparse_benchmarks.csv")

    if not os.path.exists(dict_csv) and not os.path.exists(sparse_csv):
        print("CSV-файлы в папке data/ не найдены. Сначала запустите: make bench")
        sys.exit(1)

    plot_dictionary_benchmarks(dict_csv, os.path.join("data", "dict_benchmarks_chart.png"))
    plot_sparse_benchmarks(sparse_csv, os.path.join("data", "sparse_benchmarks_chart.png"))
    plt.show()


if __name__ == "__main__":
    main()
