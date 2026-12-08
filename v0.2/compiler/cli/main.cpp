#include <cstring>
#include <unistd.h>
#include <iostream>
#include <string>
#include <vector>

#include <dirent.h>
#include <algorithm>
#include <cstdlib>
#include "compiler/core/driver.h"
#include "compiler/linker/linker.h"
#include "compiler/modules/module_manager.h"

using namespace cxi;

namespace {

const char* kVersion = "0.2.0";

void printBanner() {
    std::cout << "\033[1;36mC Xi Compiler\033[0m \033[1m" << kVersion << "\033[0m\n";
}

void printHelp() {
    std::cout << R"HELP(C Xi Compiler — сборка и запуск программ на языке C Xi

ИСПОЛЬЗОВАНИЕ:
    cxi <команда> [параметры] [файл.cxi]

КОМАНДЫ:
    build <файл.cxi>      Скомпилировать программу в исполняемый файл
    run <файл.cxi>        Скомпилировать и сразу запустить
    check <файл.cxi>      Проверить синтаксис и типы, без генерации кода
    compile <файл.cxi>    Сгенерировать ассемблер (.s)
    clean                 Удалить артефакты сборки (.cxi-build/, *.cxi.s)
    version               Показать версию компилятора
    help                  Показать эту справку
    targets               Показать доступные целевые платформы
    libs                  Показать модули и библиотеки
    doctor                Проверить установку (runtime, g++, пути библиотек)

ПАРАМЕТРЫ:
    --release             Оптимизация для скорости (уровень 2)
    --debug               Отладочная сборка без оптимизаций
    --optimize, -O        Включить оптимизацию (уровень 2)
    --target <имя>        Целевая платформа (native, portable)
    --output, -o <путь>   Путь к результату сборки
    --emit-asm            Сохранить ассемблер вместо исполняемого файла
    --emit-ir             Сохранить промежуточное представление (.ir)
    --runtime <путь>      Путь к объектному файлу рантайма libcxi
    --keep-temp           Не удалять временный ассемблер
    --quiet, -q           Минимальный вывод
    --no-color            Отключить цветной вывод
    --                    Передать остальные аргументы программе (для run)

ПРИМЕРЫ:
    cxi build main.cxi
    cxi build main.cxi --release --output app
    cxi run main.cxi arg1 arg2
    cxi check main.cxi
    cxi compile main.cxi --emit-asm
)HELP";
}

void printTargets() {
    std::cout << "Доступные целевые платформы:\n\n";
    std::cout << "  native     x86-64 (System V)      реализовано\n";
    std::cout << "  portable   LLVM backend           запланировано\n\n";
    std::cout << "Архитектура backend поддерживает добавление новых целей\n";
    std::cout << "через интерфейс cxi::Backend.\n";
}

void printLibs() {
    struct Info { const char* name; const char* what; };
    const Info builtin[] = {
        {"core", "вывод, ввод, строки, преобразования, assert, asset()"},
        {"math", "математика, тригонометрия, интерполяция"},
        {"text", "строки: поиск, замена, разбор, форматирование"},
        {"array", "списки: push/pop/sort/copy/slice, поиск, агрегаты"},
        {"collections", "словари, множества, очереди, стеки"},
        {"file", "файлы и каталоги"},
        {"system", "окружение, процессы, аргументы"},
        {"time", "время, даты, таймеры"},
        {"random", "случайные числа, выбор, перемешивание"},
        {"term", "терминал: цвета, курсор, рамки, прогресс, меню"},
        {"json", "разбор и построение JSON"},
        {"network", "TCP/UDP сокеты, HTTP-запросы"},
        {"thread", "потоки, мьютексы, каналы"},
        {"gui", "2D-интерфейсы: окна, виджеты, canvas, темы, анимация"},
        {"3d", "3D: сцены, модели OBJ, текстуры, физика, камера"},
        {"keyboards", "клавиатура в фоне: WASD, события, оси (псевдоним: keyboard)"},
        {"assets", "поиск и подключение внешних файлов (модели, текстуры)"},
    };
    std::cout << "Встроенные модули (#add имя;):\n\n";
    for (const Info& m : builtin) {
        std::string n = m.name;
        std::cout << "  " << n << std::string(14 - std::min<size_t>(13, n.size()), ' ') << m.what << "\n";
    }
    std::cout << "\nБиблиотеки на C Xi (в каталогах поиска):\n\n";
    bool any = false;
    std::vector<std::string> seen;
    for (const std::string& dir : ModuleManager::libraryDirs()) {
        DIR* d = opendir(dir.c_str());
        if (!d) continue;
        std::vector<std::string> names;
        while (dirent* e = readdir(d)) {
            std::string f = e->d_name;
            if (f.size() > 4 && f.substr(f.size() - 4) == ".cxi") names.push_back(f.substr(0, f.size() - 4));
        }
        closedir(d);
        std::sort(names.begin(), names.end());
        for (const std::string& n : names) { if (std::find(seen.begin(), seen.end(), n) != seen.end()) continue; seen.push_back(n); std::cout << "  " << n << "   (" << dir << ")\n"; any = true; }
    }
    if (!any) std::cout << "  (не найдено; см. переменную CXI_LIBS)\n";
    std::cout << "\nC / C++ библиотеки подключаются директивами #addc и #addcpp.\n";
}

void printDoctor() {
    printBanner();
#if defined(__APPLE__)
    std::cout << "платформа:   macOS (код x86-64, запуск через Rosetta 2 на Apple Silicon)\n";
#else
    std::cout << "платформа:   Linux x86-64\n";
#endif
    std::string rt;
    if (Linker::findRuntime("", rt)) std::cout << "runtime:     " << rt << "\n";
    else std::cout << "runtime:     НЕ НАЙДЕН  (задайте CXI_RUNTIME=/путь/к/libcxi_runtime.a)\n";
    std::cout << "библиотеки:  ";
    for (const std::string& d : ModuleManager::libraryDirs()) std::cout << d << " ";
    std::cout << "\n";
    const char* tools[] = {"g++", "as", "ld"};
    for (const char* t : tools) {
        std::string cmd = std::string("command -v ") + t + " >/dev/null 2>&1";
        std::cout << "инструмент:  " << t << (std::system(cmd.c_str()) == 0 ? "  есть\n" : "  НЕ НАЙДЕН\n");
    }
#if defined(__APPLE__)
    std::cout << "\nmacOS: если g++/as не найдены, выполните: xcode-select --install\n";
#endif
}

std::string helpHint() {
    return "используйте 'cxi help' для справки";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        printBanner();
        std::cout << "\n" << helpHint() << "\n";
        return 0;
    }

    std::string command = argv[1];
    if (command == "help" || command == "--help" || command == "-h") {
        printHelp();
        return 0;
    }
    if (command == "version" || command == "--version" || command == "-v") {
        printBanner();
        return 0;
    }
    if (command == "targets") {
        printTargets();
        return 0;
    }
    if (command == "doctor") {
        printDoctor();
        return 0;
    }
    if (command == "libs") {
        printLibs();
        return 0;
    }
    if (command == "clean") {
        int rc = std::system("rm -rf .cxi-build *.cxi.s");
        std::cout << "Артефакты сборки удалены\n";
        return rc == 0 ? 0 : 1;
    }

    if (command != "build" && command != "run" && command != "check" && command != "compile") {
        std::cerr << "Ошибка: неизвестная команда '" << command << "'\n";
        std::cerr << helpHint() << "\n";
        return 1;
    }

    CompileOptions opts;
    opts.color = isatty(STDOUT_FILENO) != 0;
    bool afterSeparator = false;
    for (int i = 2; i < argc; ++i) {
        std::string arg = argv[i];
        if (afterSeparator) {
            opts.runArgs.push_back(arg);
            continue;
        }
        if (arg == "--") {
            afterSeparator = true;
            continue;
        }
        if (arg == "--release") {
            opts.release = true;
        } else if (arg == "--debug") {
            opts.debug = true;
        } else if (arg == "--optimize" || arg == "-O" || arg == "-O2") {
            opts.optLevel = 2;
        } else if (arg == "--target") {
            if (i + 1 >= argc) {
                std::cerr << "Ошибка: --target требует значение\n";
                return 1;
            }
            opts.target = argv[++i];
        } else if (arg == "--output" || arg == "-o") {
            if (i + 1 >= argc) {
                std::cerr << "Ошибка: --output требует путь\n";
                return 1;
            }
            opts.output = argv[++i];
        } else if (arg == "--emit-asm") {
            opts.emit = "asm";
        } else if (arg == "--emit-ir") {
            opts.emit = "ir";
        } else if (arg == "--runtime") {
            if (i + 1 >= argc) {
                std::cerr << "Ошибка: --runtime требует путь\n";
                return 1;
            }
            opts.runtimeObj = argv[++i];
        } else if (arg == "--keep-temp") {
            opts.keepTemp = true;
        } else if (arg == "--quiet" || arg == "-q") {
            opts.quiet = true;
        } else if (arg == "--no-color") {
            opts.color = false;
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "Ошибка: неизвестный параметр '" << arg << "'\n";
            return 1;
        } else {
            if (opts.input.empty()) opts.input = arg;
            else opts.runArgs.push_back(arg);
        }
    }

    if (opts.input.empty()) {
        std::cerr << "Ошибка: не указан входной файл .cxi\n";
        std::cerr << "Пример: cxi " << command << " main.cxi\n";
        return 1;
    }

    if (command == "check") opts.checkOnly = true;
    if (command == "compile" && opts.emit.empty()) opts.emit = "asm";
    if (command == "run") opts.run = true;
    if (opts.debug) opts.optLevel = 0;
    if (opts.release) opts.optLevel = 2;

    Driver driver(std::move(opts));
    return driver.run();
}
