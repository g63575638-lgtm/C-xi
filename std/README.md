# Стандартная библиотека C Xi

Каждый каталог — отдельный модуль. Исходники модулей вместе с ядром рантайма (`runtime/`) собираются в `libcxi_runtime.a`, которая компонуется с каждой программой C Xi.

Сигнатуры функций для компилятора лежат в `compiler/semantic/stdlib_*.inc` и **генерируются** из исходников (`python3 tools/gen_sigs.py`): функция в `.cpp` с одной строкой заголовка вида `int64_t cxi_<префикс>_<имя>(...) {` автоматически становится функцией C Xi. Короткие функции удобно описывать в `.spec` файлах (`tools/gen_inline.py` превращает их в `*_gen.cpp`).

| Каталог | Модуль | Содержимое |
| --- | --- | --- |
| `core/` | `core`, `assets` | печать, ввод, преобразования, `to_str`, assert, ассеты (`asset*`, `#addasset`) |
| `math/` | `math` | математика, теория чисел, статистика, интерполяция, шум (`math_more.*`) |
| `text/` | `text` | строки (`text_more.spec`) |
| `array/` | `array` | списки (`array_more.spec`) |
| `file/` | `file` | файлы и каталоги (`file_more.spec`) |
| `time/` | `time` | время, даты, таймеры (`time_more.spec`) |
| `system/` | `system` | окружение, аргументы, процессы (`system_more.spec`) |
| `random/`, `collections/`, `json/`, `network/`, `thread/`, `term/` | одноимённые | см. docs/standard-library.md |
| `color/` | `color` | цвета (`color.spec`) |
| `gui/` | `gui` | 2D-интерфейсы, canvas (X11+Cairo или Cocoa) |
| `3d/` | `3d` | программный 3D-рендер; эффекты в `3d_fx.inc`, `3d_fx_api.inc` |
| `audio/` | `audio` | воспроизведение и синтез звука |
| `game2d/` | `game2d` | спрайты, физика, тайлы, камера |
| `keyboards/` | `keyboards` | клавиатура |
| `image/` | — | PNG/JPEG/BMP для текстур и canvas |
