#include "compiler/diagnostics/quips.h"
#include <cstring>
#include <fstream>
#include <sys/stat.h>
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
    run                   Запустить проект из текущей папки (cxi.project или main.cxi)
    new <имя>             Создать проект: --console (по умолчанию), --gui, --game2d, --game3d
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
    --no-quips            Отключить мемные фразы в сообщениях (или CXI_QUIPS=0)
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
        {"3d", "3D: сцены, OBJ, текстуры, физика, шейдеры, частицы, скайбокс, ландшафт, постобработка"},
        {"keyboards", "клавиатура в фоне: WASD, события, оси (псевдоним: keyboard)"},
        {"assets", "поиск и подключение внешних файлов (asset, #addasset)"},
        {"color", "цвета: rgb/hsv/hex, смешивание, палитры, градиенты"},
        {"audio", "звук: mp3/wav/ogg, музыка, синтез эффектов и мелодий"},
        {"game2d", "2D-игры: спрайты, физика, тайлы, камера, частицы, лучи"},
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


// ---------------------------------------------------------------------------------------------------------
// Projects: a folder with a cxi.project file (or just a main.cxi) can be built with a bare `cxi run`.
// ---------------------------------------------------------------------------------------------------------
bool isFile(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode); }
bool isDirectory(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }

std::string trimmed(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::vector<std::string> splitList(const std::string& v) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : v + ",") {
        if (c == ',') { std::string t = trimmed(cur); if (!t.empty()) out.push_back(t); cur.clear(); }
        else cur.push_back(c);
    }
    return out;
}

// Reads <dir>/cxi.project: lines "key = value" (name, main, connect, assets, out); # starts a comment.
bool loadProject(const std::string& dir, cxi::CompileOptions& opts, std::string& err) {
    std::string path = (dir.empty() ? "." : dir) + "/cxi.project";
    std::ifstream in(path);
    if (!in) return false;
    opts.projectDir = dir.empty() ? "." : dir;
    std::string line, mainFile, out;
    while (std::getline(in, line)) {
        size_t hash = line.find('#');
        if (hash != std::string::npos) line = line.substr(0, hash);
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trimmed(line.substr(0, eq)), val = trimmed(line.substr(eq + 1));
        if (key == "main") mainFile = val;
        else if (key == "connect") for (auto& v : splitList(val)) opts.projectConnect.push_back(v);
        else if (key == "assets") for (auto& v : splitList(val)) opts.projectAssets.push_back(v);
        else if (key == "out") out = val;
    }
    if (mainFile.empty()) {
        for (const char* cand : {"main.cxi", "src/main.cxi"})
            if (isFile(opts.projectDir + "/" + cand)) { mainFile = cand; break; }
    }
    if (mainFile.empty()) { err = "cxi.project: the 'main' file is not set"; return true; }
    opts.input = opts.projectDir + "/" + mainFile;
    if (!out.empty() && opts.output.empty()) opts.output = opts.projectDir + "/" + out;
    return true;
}

// Finds what to build when no file was given, or a folder / cxi.project was given.
bool resolveInput(cxi::CompileOptions& opts, std::string& err) {
    std::string in = opts.input;
    if (in.empty()) in = ".";
    if (isDirectory(in)) {
        if (loadProject(in, opts, err)) return err.empty();
        for (const char* cand : {"main.cxi", "src/main.cxi"})
            if (isFile(in + "/" + cand)) { opts.input = in + "/" + cand; return true; }
        err = "в папке '" + in + "' нет cxi.project и main.cxi";
        return false;
    }
    size_t slash = in.find_last_of('/');
    std::string base = slash == std::string::npos ? in : in.substr(slash + 1);
    if (base == "cxi.project") {
        if (loadProject(slash == std::string::npos ? "." : in.substr(0, slash), opts, err)) return err.empty();
    }
    return true;
}

int createProject(const std::string& name, const std::string& tmpl) {
    if (name.empty()) { std::cerr << "Пример: cxi new mygame [--game2d | --game3d | --gui | --console]\n"; return 1; }
    if (isDirectory(name) || isFile(name)) { std::cerr << "Ошибка: '" << name << "' уже существует\n"; return 1; }
    auto mk = [&](const std::string& d) { mkdir(d.c_str(), 0755); };
    mk(name); mk(name + "/src"); mk(name + "/assets");
    auto write = [&](const std::string& rel, const std::string& text) { std::ofstream o(name + "/" + rel); o << text; };
    write("cxi.project", "# C Xi project\nname = " + name + "\nmain = src/main.cxi\n# more files to connect (patterns allowed) and folders to embed into the program:\nconnect = src/*.cxi\nassets = assets/\n");
    std::string mainText, extraText;
    if (tmpl == "game2d") {
        mainText = "#add core;\n#add gui;\n#add game2d;\n#add keyboards;\n#connect (player.cxi);\n\nfn main() {\n    window(\"" + name + "\", 800, 500);\n    canvas(0, 0, 800, 500);\n    game_start(800, 500);\n    player_setup();\n    on_frame(update);\n    gui_run();\n}\n\nfn update(f64 dt) {\n    player_update(dt);\n    game_step(dt);\n    game_draw();\n}\n";
        extraText = "#add core;\n#add game2d;\n#add keyboards;\n\nlet hero = 0;\n\nfn player_setup() {\n    game_gravity(0.0, 900.0);\n    hero = sprite_box(100.0, 100.0, 32.0, 48.0, 0xFFC93C);\n    sprite_dynamic(hero, true);\n    let floor = sprite_box(400.0, 470.0, 800.0, 40.0, 0x44AA55);\n    sprite_static(floor, true);\n}\n\nfn player_update(f64 dt) {\n    sprite_set_vx(hero, to_float(axis_x()) * 220.0);\n    if (key_pressed(KEY_SPACE) && sprite_on_ground(hero)) { sprite_set_vy(hero, -520.0); }\n}\n";
        write("src/player.cxi", extraText);
    } else if (tmpl == "game3d") {
        mainText = "#add core;\n#add gui;\n#add 3d;\n#add keyboards;\n#connect (world.cxi);\n\nfn main() {\n    window(\"" + name + "\", 800, 500);\n    let cv = canvas(0, 0, 800, 500);\n    build_world(800, 500);\n    scene_attach(world_scene(), cv);\n    on_frame(update);\n    gui_run();\n}\n\nfn update(f64 dt) {\n    camera_orbit(world_scene(), scene_time(world_scene()) * 20.0, 20.0, 8.0, 0.0, 1.0, 0.0);\n}\n";
        write("src/world.cxi", "#add core;\n#add 3d;\n\nlet w = 0;\n\nfn world_scene() -> i64 { return w; }\n\nfn build_world(i64 width, i64 height) {\n    w = scene(width, height);\n    scene_sky(w, 0x3C9BF0, 0xC8E9FF);\n    let ground = plane(w, 20.0, 20.0);\n    object_color(ground, 0x4FA84A);\n    let c = cube(w, 2.0);\n    object_position(c, 0.0, 1.0, 0.0);\n    object_color(c, 0xFFC93C);\n    object_shadow(c, true);\n}\n");
    } else if (tmpl == "gui") {
        mainText = "#add core;\n#add gui;\n\nfn main() {\n    window(\"" + name + "\", 420, 260);\n    let l = label(\"Hello from C Xi!\", 20, 20);\n    set_font_size(l, 24.0);\n    let b = button(\"Click me\", 20, 80, 160, 44);\n    on_click(b, clicked);\n    gui_run();\n}\n\nfn clicked(i64 id) {\n    println(\"clicked\");\n}\n";
    } else {
        mainText = "#add core;\n#connect (util.cxi);\n\nfn main() {\n    println(greet(\"" + name + "\"));\n}\n";
        write("src/util.cxi", "#add core;\n\nfn greet(str who) -> str {\n    return \"Hello, \" + who + \"!\";\n}\n\n// A connected file can have its own main(): it runs when you do `cxi run src/util.cxi`\n// and is ignored when the file is connected to a bigger program.\nfn main() {\n    println(greet(\"util\"));\n}\n");
    }
    write("src/main.cxi", mainText);
    write("README.md", "# " + name + "\n\nRun it:  `cxi run`   (or `cxi run src/main.cxi`)\nBuild it: `cxi build --release`\n\nFiles of the project are listed in `cxi.project`; put models, textures, sounds, html, js ... into `assets/` -\nthey are built into the program and found with `asset(\"name\")`.\n");
    std::cout << "Создан проект '" << name << "' (" << (tmpl.empty() ? "console" : tmpl) << ")\n  cd " << name << " && cxi run\n";
    return 0;
}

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

    if (command == "new" || command == "init") {
        std::string name, tmpl;
        for (int i = 2; i < argc; ++i) {
            std::string a = argv[i];
            if (a == "--game2d") tmpl = "game2d";
            else if (a == "--game3d") tmpl = "game3d";
            else if (a == "--gui") tmpl = "gui";
            else if (a == "--console") tmpl = "console";
            else if (name.empty()) name = a;
        }
        return createProject(name, tmpl);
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
        } else if (arg == "--no-quips") {
            cxi::setQuipsEnabled(false);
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

    {
        std::string perr;
        if (!resolveInput(opts, perr)) {
            std::cerr << "Ошибка: " << perr << "\n";
            return 1;
        }
        if (!perr.empty()) { std::cerr << "Ошибка: " << perr << "\n"; return 1; }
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
