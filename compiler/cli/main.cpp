#include <cstring>
#include <unistd.h>
#include <iostream>
#include <string>
#include <vector>

#include "compiler/core/driver.h"

using namespace cxi;

namespace {

const char* kVersion = "0.1.1";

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
    libs                  Показать доступные модули стандартной библиотеки

ПАРАМЕТРЫ:
    --release             Оптимизация для скорости (уровень 2)
    --debug               Отладочная сборка без оптимизаций
    --optimize, -O        Включить оптимизацию (уровень 2)
    --target <имя>        Целевая ОС ассемблера: native (по умолчанию), linux, macos
    --output, -o <путь>   Путь к результату сборки
    --emit-asm            Сохранить ассемблер вместо исполняемого файла
    --emit-ir             Сохранить промежуточное представление (.ir)
    --runtime <путь>      Путь к библиотеке рантайма libcxi_runtime.a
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
    std::cout << "Доступные целевые платформы (x86-64, System V ABI):\n\n";
    std::cout << "  native    ОС, на которой собран компилятор (по умолчанию)\n";
    std::cout << "  linux     формат ELF (GNU as / g++)\n";
    std::cout << "  macos     формат Mach-O (clang; на Apple Silicon — через Rosetta 2)\n\n";
    std::cout << "Архитектура backend поддерживает добавление новых целей\n";
    std::cout << "через интерфейс cxi::Backend.\n";
}

void printLibs() {
    std::cout << "Модули стандартной библиотеки C Xi:\n\n";
    const char* implemented[] = {"core", "math", "text", "array", "file", "time", "random", "system"};
    const char* planned[] = {"collections", "thread", "network", "json"};
    for (const char* m : implemented) std::cout << "  " << m << "\n";
    std::cout << "\nЗапланированы (не реализованы в 0.1):\n";
    for (const char* m : planned) std::cout << "  " << m << "\n";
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
