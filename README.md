# C Xi (Cξ) 0.2

**C Xi** — самостоятельный язык программирования со строгой статической типизацией и нативной компиляцией. Компилятор написан на C++20: собственные лексер, парсер, AST, анализатор типов, IR, оптимизатор и backend x86-64. Рантайм и стандартная библиотека — на C++.

Версия 0.2 добавила (в последнем обновлении — модули **audio** и **game2d**, шейдеры/частицы/скайбокс/ландшафт/постобработка в 3D, `#addasset`, проекты `cxi.project`, шутки в ошибках, ещё ~430 функций стандартной библиотеки): большую стандартную библиотеку (терминал, JSON, сеть, потоки…), **2D GUI с полной свободой** (окна, виджеты, темы от минимализма до Frutiger Aero, canvas, анимации, drag-and-drop), **3D-библиотеку** (сцены, модели OBJ, текстуры, физика, камера, игры), библиотеку **keyboards** (клавиши в фоне, WASD), **#connect** (несколько файлов в одной программе), **#addc / #addcpp** (подключение C и C++ библиотек без обёрток), **внешние ассеты** (модели, текстуры), библиотеки, написанные на самом C Xi, и пример — **шахматы с ботом и анимацией**.

```
#add core;

fn main() {
    println("Hello, C Xi!");
}
```

## Содержание

1. [Установка и запуск (Linux, macOS)](#установка-и-запуск)
2. [Быстрый тур по языку](#быстрый-тур-по-языку)
3. [Директивы: #add, #connect, #addc, #addcpp, #link](#директивы)
4. [Модули стандартной библиотеки](#модули-стандартной-библиотеки)
5. [2D GUI](#2d-gui)
6. [3D](#3d)
7. [Клавиатура (keyboards)](#клавиатура-keyboards)
8. [Внешние ассеты](#внешние-ассеты)
9. [Как писать свои библиотеки](#как-писать-свои-библиотеки)
10. [Подключение C и C++ библиотек](#подключение-c-и-c-библиотек)
11. [Проекты из нескольких файлов](#проекты-из-нескольких-файлов)
12. [Шутки в ошибках](#шутки-в-ошибках)
13. [Примеры](#примеры)
14. [Командная строка](#командная-строка)
15. [Ограничения](#ограничения)

---

## Установка и запуск

Нужны: компилятор C++20 (GCC 11+ / Clang 14+), CMake 3.16+, `g++` и `as`/`ld` (binutils) для сборки программ C Xi.

### Linux

```bash
sudo apt install build-essential cmake                    # Debian/Ubuntu
sudo apt install libx11-dev libcairo2-dev                 # нужно для окон GUI и 3D-окна (необязательно)

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

./build/cxi doctor                  # проверка установки
./build/cxi run examples/hello.cxi
```

Без `libx11-dev`/`libcairo2-dev` всё собирается, но окна GUI недоступны (программа честно скажет об этом). Терминальные программы, 3D-рендер в картинку (`save_image`), keyboards в терминале и всё остальное работают.

Установка в систему: `sudo cmake --install build --prefix /usr/local`. Тогда `cxi` можно запускать откуда угодно, библиотеки на C Xi попадут в `/usr/local/share/cxi/libs`.

### macOS (MacBook, в том числе Apple Silicon)

Компилятор генерирует код x86-64; на Mac он собирается с флагом `-arch x86_64` и работает на Apple Silicon через Rosetta 2. Это **не проверялось на реальном Mac автором** — поддержка сделана «по best effort», если что-то не заработало, пришлите вывод `cxi doctor`.

```bash
xcode-select --install              # g++ / as / ld (один раз)
softwareupdate --install-rosetta    # только Apple Silicon (один раз)
brew install cmake                  # если нет cmake

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4

./build/cxi doctor
./build/cxi run examples/hello.cxi
```

Ошибка `error: C Xi runtime object not found; set CXI_RUNTIME or use --runtime` из версии 0.1 исправлена: теперь рантайм ищется рядом с `cxi`, в каталоге сборки, в `/opt/homebrew/lib/cxi` и `/usr/local/lib/cxi`. Если всё равно не нашёл:

```bash
export CXI_RUNTIME="$PWD/build/libcxi_runtime.a"
```

#### Окна GUI на macOS (шахматы, 3D, интерфейсы)

В 0.2 есть нативное окно Cocoa, рисование идёт через системные CoreGraphics и CoreText — **ничего дополнительно ставить не нужно** (ни Cairo, ни XQuartz). Чтобы окна заработали, достаточно собрать заново:

```bash
cd C-Xi
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
#   в выводе должна быть строка:  C Xi: GUI enabled (Cocoa window, CoreGraphics drawing)
cmake --build build -j4
./build/cxi run examples/gui/chess.cxi
```

**Важно:** это окно написано без возможности проверить на реальном Mac. Возможны ошибки компиляции или мелкие странности (шрифты, мышь, клавиши, чёткость на Retina). Если что-то не заработало, пришлите текст ошибки. Выключить GUI: `-DCXI_GUI=OFF`.

---

## Быстрый тур по языку

```
#add core;
#add array;
#add math;

record Point { f64 x; f64 y; }

enum Color { Red, Green, Blue }

let total = 0;                       // глобальная переменная (изменяемая)

fn dist(Point a, Point b) -> f64 {
    let dx = a.x - b.x;
    let dy = a.y - b.y;
    return sqrt(dx * dx + dy * dy);
}

fn main() {
    let p = Point { x: 0.0, y: 0.0 };
    let q = Point { x: 3.0, y: 4.0 };
    println("distance:", dist(p, q));     // println принимает любое число аргументов

    let xs: list<i64> = [5, 3, 8];
    push(xs, 1);
    sort(xs);
    each (x in xs) { total = total + x; }
    println(xs, total);

    for (i64 i = 0, i < 3, i+) { println(i); }
    repeat (2) { println("hi"); }

    attempt { fail("boom"); } catch (e) { println("caught:", e); }
}
```

Кратко: `fn` (можно и `main()` без `fn`), `let`/`const`, типы `i8…i64, u8…u64, f32, f64, bool, char, str, list<T>, array<T,N>`, `record`, `enum`, `match`, `guard`, `defer`, приведение `x as f64`. Функцию можно передать как обработчик (`on_click(btn, моя_функция)`) — это именованная функция, замыканий нет. Подробности: [docs/syntax.md](docs/syntax.md), [docs/types.md](docs/types.md).

---

## Директивы

Все директивы ставятся в начале файла.

```
#add core;                 // встроенный модуль или библиотека на C Xi
#add gui;
#connect (screens/home.cxi);       // присоединить другой файл (или целый каталог) к программе
#addc <math.h>;            // C-библиотека (системный заголовок)
#addc "mylib.h";           // свой C-заголовок
#addcpp "geom.hpp";        // C++ заголовок
#link "geom.cpp";          // дополнительный C/C++ исходник или -lимя
```

**`#connect (путь);`** ставится сразу после `#add`. Присоединённый файл становится частью программы: его функции и глобальные переменные видны во всех файлах, как будто всё написано в одном. Путь относителен файла с директивой; можно указать каталог — подключатся все `.cxi` в нём. Повторное подключение того же файла безопасно, циклы обнаруживаются.

```
// main.cxi
#add core;
#connect (helper.cxi);
fn main() { println(twice(21)); }

// helper.cxi
fn twice(i64 x) -> i64 { return x * 2; }
```

Переключение «кода по кнопке» в GUI делается экранами: каждый подключённый файл строит свой экран (`screen("имя")`), кнопка `button_goto(b, "имя")` переключает — см. `examples/gui/app/`.

---

## Модули стандартной библиотеки

`cxi libs` показывает список; полный справочник сигнатур (более 700 функций) — [docs/api.md](docs/api.md), описания — [docs/standard-library.md](docs/standard-library.md).

| Модуль | Что внутри |
| --- | --- |
| `core` | вывод/ввод, преобразования, assert, bench, `asset()` |
| `math` | математика, тригонометрия, интерполяция, константы |
| `text` | строки: поиск, замена, разбор, выравнивание |
| `array` | списки: `push/pop/sort/copy/slice`, поиск, агрегаты |
| `collections` | словари, множества, очереди, стеки |
| `file` | файлы и каталоги |
| `system`, `time`, `random` | окружение/процессы, время/таймеры, случайные числа |
| `term` | терминал: цвета, курсор, рамки, баннеры, прогресс, меню (почти уровень C++/ncurses) |
| `json`, `network`, `thread` | JSON, TCP/UDP/HTTP, потоки и мьютексы |
| `gui` | 2D-интерфейсы (≈280 функций) |
| `3d` | 3D-сцены и игры (≈215 функций): физика, **шейдеры на C Xi** (в т.ч. ray marching), частицы, скайбокс, ландшафт на шуме Перлина, постобработка, объёмные лучи — [docs/3d-effects.md](docs/3d-effects.md) |
| `keyboards` | клавиши в фоне |
| `assets` | поиск внешних файлов, `#addasset`: встраивание любых файлов в программу |
| `color` | цвета: `rgb`, `hsv`, hex, смешивание, палитры, градиенты |
| `audio` | звук: mp3/wav/ogg, музыка, синтез эффектов и мелодий — [docs/audio.md](docs/audio.md) |
| `game2d` | 2D-игры: спрайты, физика, тайловые карты, камера, частицы, лучи — [docs/game2d.md](docs/game2d.md) |

Стандартная библиотека в этой версии выросла примерно на 430 функций: `to_str`/`to_string`/`typeof`, `to_int/to_float/to_bool/to_char/to_fixed`, десятки функций для `math` (теория чисел, статистика, интерполяции и easing, интегрирование/дифференцирование, шум Перлина/симплекс/ячеистый/value, `fbm`), `text` (регистры, склонение `plural`, расстояние Левенштейна, `between`, `wrap`, `sparkline`…), `file`, `time` (даты, ISO-недели, `human_duration`), `system`, `array` (`linspace`, `cumsum`, `correlation`, бинарный поиск…). Пользовательская функция с тем же именем и сигнатурой всегда перекрывает встроенную.

Есть и «авторские» мелочи: `banner`, `rainbow`, `typewriter`, `roman`, `random_word`, `dice`, `bench`, `sparkline` и др.

---

## 2D GUI

Подключение: `#add gui;`. Linux: окна X11 + Cairo, **нужны `libx11-dev libcairo2-dev`**; macOS: нативное окно Cocoa (см. выше). Все объекты — числовые дескрипторы (`i64`), стиль у каждого виджета настраивается независимо.

```
#add core;
#add gui;

fn hello(i64 b) { set_text(b, "Спасибо!"); }

fn main() {
    window("Привет", 480, 320);
    theme("aero");                         // aero, light, dark, minimal, glass, neon, retro, pastel, sunset, paper, maximal
    heading("Мой первый интерфейс", 30, 20);
    let b = button("Нажми меня", 30, 90, 200, 48);
    on_click(b, hello);
    set_radius(b, 24.0);                   // любой виджет: цвет, градиент, тень, скругление, шрифт…
    set_gradient(b, 0xFF8A00, 0xFF2D55, true);
    set_shadow(b, 18.0, 0.0, 6.0, 0x000000);   // размытие, сдвиг x, сдвиг y, цвет
    gui_run();
}
```

Что есть:

- **Виджеты:** `label, heading, button, checkbox, radio, slider, progress, textbox, dropdown, listbox, tabs, panel, image, link`, прокрутка (`set_scrollable`), подсказки (`set_tooltip`), `message_box`.
- **Стиль:** `theme(...)` целиком или `set_bg/set_gradient/set_shadow/set_radius/set_font_size/set_style(id, "имя", число)` для каждого виджета; `theme_color(...)` — собственная тема «с нуля».
- **Экраны и ссылки:** `screen`, `show_screen`, `button_goto`, `button_back`, `button_url`, `link`.
- **Анимация:** `animate(id, "x"|"y"|"w"|"h"|"opacity"|"value", цель, мс, "ease_out"|"bounce"|"elastic"|"back"|…)`, `animate_then`, `fade_in/out`, `slide_to`, таймеры `after`/`every`.
- **Полная свобода рисования:** виджет `canvas` + `on_draw`: линии, прямоугольники, окружности, пути, градиенты (линейные/радиальные), текст (в т.ч. повёрнутый), изображения (`draw_image`, `draw_image_part`, `draw_image_ex` — части/поворот/прозрачность), обрезка `clip_rect`, пунктир `line_dash`, режимы смешивания.
- **Мышь и ввод:** `set_draggable(id, вкл, внутри_окна)` + `on_drop` — перетаскивание любого виджета; `on_mouse_down/up/move/wheel`, `mouse_dx/dy`, `mouse_lock` (захват для 3D-камеры), `set_cursor`, буфер обмена.
- **Кадровый цикл:** `on_frame(fn(f64 dt))` — для игр и плавных анимаций.
- **Без окна (тесты, CI):** `CXI_GUI_HEADLESS=1`, `inject_click/key/move/...`, `screenshot("a.png")`.

Пример максимальной свободы: `examples/gui/chess.cxi` целиком рисуется на canvas, фигуры анимируются «прыжком». Многофайловое приложение: `examples/gui/app/`. Подробно: [docs/gui.md](docs/gui.md).

---

## 3D

Подключение: `#add 3d;`. Программный растеризатор (без GPU и внешних библиотек): z-буфер, освещение Блинна-Фонга, туман, небо, плоские тени, текстуры с билинейной фильтрацией, billboard-спрайты, OBJ+MTL.

```
#add core;
#add 3d;
#add gui;

fn main() {
    window("3D", 640, 480);
    let s = scene(640, 480);
    scene_sky(s, 0x2B5FA8, 0xBFD9F2);
    camera_orbit(s, 35.0, 25.0, 8.0, 0.0, 0.5, 0.0);   // углы, расстояние, точка взгляда
    light_direction(s, -0.5, -1.0, -0.6, 0xFFFFFF, 1.0);

    let floor = plane(s, 12.0, 12.0);
    object_checker(floor, 0xFFFFFF, 0x555566, 8.0);
    let c = cube(s, 1.5);
    object_position(c, 0.0, 2.0, 0.0);
    object_color(c, 0xE5533D);
    object_dynamic(c, true);                          // подчиняется гравитации
    object_solid(floor, true);
    scene_gravity(s, 0.0, -9.8, 0.0);
    object_move_to(c, 2.0, 0.0, 3.0, 4.0, 1);   // плавно за 4 секунды (ease: 0 линейно, 1 плавно, 2 разгон, 3 торможение, 4 «с перелётом», 5 быстро)

    let cv = canvas(0, 0, 640, 480);
    scene_attach(s, cv);        // сцена сама двигает физику и рисуется каждый кадр
    gui_run();
}
```

- **Свобода игр:** объекты двигаются в любой момент, в том числе из фоновых колбэков и таймеров (`object_position/move/rotate/scale`, твины `object_move_to/rotate_to/scale_to`, скорость/вращение/гравитация/столкновения AABB, `scene_on_collide(fn(i64, i64))`, `object_on_ground`, `raycast`, `pick` по пикселю).
- **Камеры:** `camera_orbit`, `camera_fps` (+ `camera_walk/look`), `camera_follow(s, объект, dx, dy, dz, плавность)`.
- **Меши:** примитивы (куб, шар, цилиндр, конус, тор, пирамида, плоскость, спрайт), `load_obj("model.obj")`, собственные меши через `mesh_new/vertex/uv/triangle/finish`.
- **Без окна:** `render(s)` + `save_image(s, "out.png")`, `pixel(s, x, y)` — удобно для тестов.

Готовая мини-игра (собери 8 монет, WASD, прыжок): `examples/3d/game3d.cxi`. Большая аркада от первого лица **Coin Rush** (меню, low-poly остров, текстуры, лава, враги, батуты, комбо, волны): `./build/cxi run examples/3d/coin_rush.cxi`. Подробно: [docs/3d.md](docs/3d.md); шейдеры, частицы, небо, ландшафт, постобработка — [docs/3d-effects.md](docs/3d-effects.md).

---

## Клавиатура (keyboards)

```
#add keyboards;
```

Читает клавиши **в фоновом потоке** — всю программу, в цикле, или по событию (на выбор).

```
fn jump() { /* ... */ }

fn main() {
    keys_mode("auto");              // auto | window | terminal | global
    key_on(KEY_SPACE, jump);        // по событию: вызов функции при нажатии
    while (!key_down(KEY_Q)) {      // в цикле: состояние клавиши прямо сейчас
        x = x + axis_x();           // -1/0/+1 по A/D и ←/→     (axis_y() — W/S, ↑/↓)
        if (key_pressed(KEY_E)) { ... }   // «только что нажата» (один раз)
        sleep(16);
    }
}
```

| Режим | Откуда читает |
| --- | --- |
| `window` | события окна GUI/3D (работает и в фоне окна) |
| `terminal` | терминал (raw-режим); в терминале нет «отпускания» клавиши — оно эмулируется таймаутом `keys_hold_ms(мс)` |
| `global` | любые клавиши системы, даже когда окно не в фокусе (Linux/X11) |
| `auto` | окно, если оно есть, иначе терминал |

Функции: `key_down/pressed/released`, `any_key_down`, `key_last`, `keys_down`, `key_next`/`key_wait`, `key_on/key_on_release/key_on_any/key_off_all`, `axis(минус, плюс)`, `axis_x()`, `axis_y()`, `key("w")`, `key_name(код)`. Константы `KEY_A…KEY_Z, KEY_0…KEY_9, KEY_UP/DOWN/LEFT/RIGHT, KEY_SPACE, KEY_ENTER, KEY_ESC, KEY_SHIFT…`. Пример: `examples/keyboards/wasd.cxi`.

---

## Внешние ассеты

Положите модели и картинки в папку **`assets/`** рядом с программой (или рядом с исходником) — и называйте их по короткому имени:

```
let tex = texture_load("brick.png");       // assets/brick.png
let m = load_obj(s, "ship.obj");           // assets/ship.obj + ship.mtl (+ текстуры из .mtl)
draw_image("logo.png", 10, 10, 128, 128);  // GUI
let full = asset("brick.png");             // полный путь (для своих нужд)
```

Порядок поиска: путь как есть → текущая папка → папки из `assets_dir("путь")` → папка запущенного исходника → папка исполняемого файла → их подпапки `assets/` → переменная `CXI_ASSETS` (список через `:`). `asset_exists("имя")` проверяет наличие.

Форматы: **изображения** PNG (все типы, interlaced), JPEG (baseline), BMP, TGA, PPM — встроенный декодер, ImageMagick не нужен; **модели** OBJ (+MTL, текстуры из `map_Kd`). Прогрессивный JPEG не поддерживается — пересохраните как baseline. Пример: `examples/assets/`.

---

## Как писать свои библиотеки

Есть три способа — от самого простого к самому мощному.

### 1. Библиотека на самом C Xi (проще всего)

Библиотека — **обычный `.cxi`-файл без `main`**. Положите `mylib.cxi` рядом с программой (или в `libs/`) и подключите `#add mylib;`. Все её функции и глобальные переменные становятся доступны.

```
// libs/greeter.cxi
// greeter — приветствия.
//   #add greeter;
//   println(hello("мир"));
#add text;                       // библиотека может сама подключать модули и другие библиотеки

fn hello(str who) -> str {
    return "Привет, " + who + "!";
}
fn shout(str s) -> str { return upper(s) + "!!!"; }
```

```
// main.cxi
#add core;
#add greeter;
fn main() { println(hello("мир"), shout("ура")); }
```

Где ищется `#add имя;`: рядом с файлом → `./libs/` → каталог из переменной `CXI_LIBS` (список через `:`) → `libs/` рядом с `cxi` → `/usr/local/share/cxi/libs` → `/opt/homebrew/share/cxi/libs` → `libs/` исходного дерева. Чтобы библиотека была доступна везде, положите файл в `libs/` репозитория и выполните `cmake --install build`, либо в любой каталог из `CXI_LIBS`. Готовые примеры: `libs/vecmath.cxi` (векторы Vec2/Vec3), `libs/stats.cxi` (статистика).

Советы: давайте функциям понятные префиксы (`v3_add`, а не `add`) — пространство имён общее; в начале файла пишите комментарий с примером использования; циклические подключения запрещены.

### 2. Библиотека на C или C++ (без изменений кода)

Напишите обычный заголовок и исходник — C Xi подключит их как есть, см. [следующий раздел](#подключение-c-и-c-библиотек).

### 3. Встроенный модуль рантайма (самый быстрый, как `math` или `gui`)

Для модулей, которые должны быть частью самого языка:

1. Напишите C++-файл `std/mymod/mymod.cpp`. Экспортируемые функции — `extern "C"`, определение с начала строки, имена с префиксом `cxi_mymod_`:

   ```cpp
   #include "runtime/cxi_internal.h"
   extern "C" {
   int64_t cxi_mymod_triple(int64_t x) { return x * 3; }
   double  cxi_mymod_half(double x) { return x / 2; }
   // const ANSWER: i64 = 42
   }
   ```
   Типы: `int64_t`→`i64`, `double`→`f64`, `cxbool`→`bool`, `CxiStr*`→`str`, `CxFn0/CxFnI/CxFnF`→`fn()/fn(i64)/fn(f64)`, `CxIntList`→`list<i64>`, и т.д. (таблица `TYPES` в `tools/gen_sigs.py`).
2. Добавьте строку в словарь `MODULES` в `tools/gen_sigs.py`: `"mymod": {"sources": ["std/mymod/mymod.cpp"], "prefix": "cxi_mymod_", "skip": set(), "stub": None, "stub_msg": ""},` — и запустите `python3 tools/gen_sigs.py`: создастся `compiler/semantic/stdlib_mymod.inc` (`triple(i64) -> i64`, `half(f64) -> f64`).
3. Подключите таблицу: `#include "compiler/semantic/stdlib_mymod.inc"` рядом с остальными в конце `compiler/semantic/stdlib_table.cpp`; добавьте `"mymod"` в `builtinModuleNames()` в `compiler/modules/module_manager.cpp`; добавьте `std/mymod/mymod.cpp` в `CXI_RUNTIME_SOURCES` в `CMakeLists.txt`.
4. Пересоберите: `cmake --build build -j`. Теперь `#add mymod;` работает, а `python3 tools/gen_docs.py` добавит модуль в `docs/api.md`.

Подробнее и с разбором: [docs/libraries.md](docs/libraries.md).

---

## Подключение C и C++ библиотек

`#addc` и `#addcpp` работают как `#add`: после директивы функции, структуры, константы (`#define`, `enum`) и классы из заголовка доступны **с тем же синтаксисом имён, что в C/C++** — никаких обёрток писать не нужно.

```
#add core;
#addc <math.h>;          // системная C-библиотека
#addc "cnt.h";           // свой C-заголовок; cnt.c рядом с ним компилируется автоматически
#addcpp "geom.hpp";      // C++: пространства имён, std::string, std::vector
#link "geom.cpp";        // дополнительный исходник, или #link "m"  →  -lm

fn main() {
    println(sqrt(2.0), pow(2.0, 10.0));
    let c = counter_new(10);              // C-структуры — как непрозрачные указатели
    counter_add(c, 5);
    println(counter_get(c), CNT_MAX);
    counter_free(c);
    println(geom::area_circle(2.0), geom::greet("C Xi"));   // C++ имена с ::
}
```

- Если для `x.h` есть `x.c`/`x.cpp` рядом — исходник компилируется и линкуется сам; чужие библиотеки подключайте через `#link "имя"` (флаг `-l`).
- Поддерживаются: свободные функции, перегрузки, пространства имён, `inline`-функции, `std::string` и `std::vector` (чисел/строк) как параметры и результаты, `enum`, `#define`-константы, указатели на структуры (как непрозрачные дескрипторы).
- Что видно компилятору, можно посмотреть: `CXI_FFI_VERBOSE=1 cxi run файл.cxi`.
- Если библиотека «подогнана» под C Xi (экспортирует функции в стиле `cxi_…`), её можно подключать как встроенный модуль (способ 3).
- Ограничения: шаблоны (`template<…>`) пропускаются — оберните нужную специализацию обычной функцией; макросы-функции не переносятся; заголовки с очень сложным препроцессором лучше обернуть своим тонким `.h`.

Пример: `examples/ffi/`. Подробно: [docs/libraries.md](docs/libraries.md).

---

## Проекты из нескольких файлов

`#connect (a.cxi, lib/*.cxi, ui/**/*.cxi);` — маски и несколько путей, циклические подключения можно, `main()` подключённых файлов игнорируется (его можно запускать отдельно для отладки). `#addasset (assets/);` встраивает любые файлы — модели, текстуры, звуки, `.html`, `.js` — прямо в программу: `asset_text("page.html")`, `asset("model.obj")`, `asset_list()`. Папка с файлом `cxi.project` собирается просто `cxi run`; шаблон — `cxi new игра --game2d`. Подробно: [docs/projects.md](docs/projects.md).

## Шутки в ошибках

При ошибках компилятор добавляет строку `= cxi says: …` (или короткую фразу после успешной сборки, а в консоли — при падении программы). Фразы подбираются по виду ошибки, повторяющаяся ошибка получает «саркастичный» комментарий. Выключается флагом `--no-quips` или `CXI_QUIPS=0`.

---

## Примеры

| Файл | Что показывает |
| --- | --- |
| `examples/hello.cxi` и др. | основы языка (проверяются тестами) |
| `examples/gui/chess.cxi` | **шахматы против бота** с анимацией (4 уровня, рокировка, взятие на проходе, мат/пат, отмена хода) |
| `examples/gui/app/` | многофайловое GUI-приложение: `#connect`, экраны, темы, анимации |
| `examples/3d/game3d.cxi` | 3D-игра: монеты, WASD, прыжок, физика, камера |
| `examples/3d/coin_rush.cxi` | Coin Rush: аркада от 1-го лица — меню, процедурные текстуры, лава, враги, батуты, комбо |
| `examples/3d/terrain_world.cxi` | процедурный мир: ландшафт, небо с облаками, костёр, объёмные лучи, пост-эффекты (клавиши 1–6) |
| `examples/3d/raymarch.cxi` | ray marching: свой шейдер рисует сцену без мешей |
| `examples/game2d/platformer.cxi` | платформер на `game2d`: тайлы, физика, монеты, враги, камера, звуки |
| `examples/audio/audio_demo.cxi` | звуки без файлов, мелодия, музыка |
| `examples/assets/` | подключение модели OBJ и текстур |
| `examples/ffi/` | C и C++ библиотеки |
| `examples/keyboards/wasd.cxi` | клавиши в терминале |
| `examples/terminal/rainbow.cxi` | возможности терминального модуля |

Запуск: `./build/cxi run examples/gui/chess.cxi` (окно нужно `libx11-dev libcairo2-dev`).

---

## Командная строка

```text
cxi build <файл.cxi>      собрать исполняемый файл
cxi run <файл.cxi>        собрать и запустить
cxi run                   запустить проект из текущей папки (cxi.project, main.cxi или src/main.cxi)
cxi new <имя> [--gui|--game2d|--game3d]   создать проект-шаблон
cxi check <файл.cxi>      проверить синтаксис и типы
cxi compile <файл.cxi>    сгенерировать ассемблер
cxi libs                  модули и библиотеки
cxi doctor                проверка установки (runtime, g++, пути)
cxi clean | version | help | targets
```

Параметры: `--release` (оптимизация), `--debug`, `--output/-o путь`, `--emit-asm`, `--emit-ir`, `--runtime путь`, `--quiet`, `--no-color`, `--no-quips` (без шуток в ошибках); аргументы программе — после `--`.

Переменные окружения: `CXI_RUNTIME` (путь к `libcxi_runtime.a`), `CXI_LIBS` (каталоги библиотек), `CXI_ASSETS` (каталоги ассетов), `CXI_FFI_VERBOSE`, `CXI_GUI_HEADLESS`, `CXI_GUI_MAX_MS`, `CXI_AUDIO=off` (без звука), `CXI_QUIPS=0` (без шуток).

Тесты: `bash tests/run_tests.sh` (примеры, возможности FFI/GUI/3D/keyboards, шахматная логика, негативные тесты).

---

## Ограничения

Честно о том, что есть и чего нет:

- **Основная платформа — Linux x86-64.** macOS — поддержка «по best effort» (x86-64 через Rosetta 2) и нативное окно Cocoa — всё это написано без проверки на реальном Mac. Windows и ARM-нативный backend не реализованы.
- **GUI и окна 3D** на Linux требуют X11 и Cairo (`libx11-dev libcairo2-dev`; Wayland — только через XWayland); на macOS окно Cocoa без дополнительных библиотек (см. выше).
- **3D — программный рендер** на CPU: подходит для простых игр и визуализаций, не для тяжёлых сцен (сотни тысяч треугольников — около 50 мс на кадр, миллионы — нет); шейдеры на C Xi вызываются на каждый пиксель, поэтому ray marching работает с `shader_scale` 2–4. Прогрессивный JPEG не читается.
- **audio** использует системный проигрыватель (afplay / paplay / mpg123 / ffplay …): без него звука нет, задержка старта — десятки миллисекунд; не проверено на реальном Mac.
- **keyboards** в терминале не может узнать об отпускании клавиши (используется эмуляция по таймауту); глобальный режим — только X11.
- **FFI** понимает типичные C/C++ заголовки, но пропускает шаблоны и функции-макросы.
- В языке нет замыканий (обработчики — именованные функции), методов (`x.push()` пишется `push(x, …)`), обобщённых типов.
- Свобода не значит простоту: сложный интерфейс или игра — это много кода; библиотеки лишь убирают рутину.

Лицензия — см. [LICENSE](LICENSE). Документация: [docs/](docs/).
