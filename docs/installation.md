# Установка и сборка

## Требования

| Компонент | Версия | Назначение |
| --- | --- | --- |
| C++ компилятор | GCC 11+ / Clang 14+ | сборка компилятора |
| CMake | 3.16+ | система сборки |
| `g++` | — | компоновщик и ассемблер программ C Xi |
| `as`, `ld` | binutils | ассемблирование и компоновка |
| Python | 3.8+ | вспомогательные скрипты (необязательно) |

Проверено на Debian/GCC 14, Linux x86-64. Для окон GUI дополнительно: `libx11-dev libcairo2-dev`. Проверка установки: `cxi doctor`.

### macOS

См. раздел «macOS» в [README](../README.md#macos-macbook-в-том-числе-apple-silicon): `xcode-select --install`, на Apple Silicon — Rosetta 2 (`softwareupdate --install-rosetta`); программы собираются как x86-64. Окна GUI на Mac — нативное окно Cocoa, внешние библиотеки не нужны. Не проверялось на реальном Mac.

## Сборка

```bash
git clone <репозиторий> C-Xi
cd C-Xi

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Результат:

```text
build/cxi                    компилятор
build/libcxi_runtime.a       рантайм для программ C Xi
```

## Проверка

```bash
./build/cxi version
./build/cxi run examples/hello.cxi
```

Ожидаемый вывод:

```text
Hello, C Xi!
Your name: Welcome, 
```

## Установка

```bash
cmake --install build --prefix /usr/local
```

Будут установлены:

```text
/usr/local/bin/cxi
/usr/local/lib/cxi/libcxi_runtime.a
/usr/local/share/cxi/std/...
/usr/local/share/cxi/examples/...
```

Компилятор ищет рантайм в следующем порядке:

1. путь из `--runtime`;
2. переменная окружения `CXI_RUNTIME`;
3. `libcxi_runtime.a` рядом с исполняемым файлом `cxi` (а также `runtime/`, `../lib/cxi/`, `../runtime/`);
4. каталог сборки, в котором собран этот `cxi`;
5. `/opt/homebrew/lib/cxi/` и `/usr/local/lib/cxi/`;
6. `./libcxi_runtime.a`.

## Использование

```bash
cxi build examples/collections.cxi
cxi run examples/collections.cxi
cxi check examples/collections.cxi
cxi compile examples/collections.cxi --emit-asm
```

См. [README.md](../README.md) и [docs/compiler.md](compiler.md).

## Сборка в режиме отладки

```bash
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug -j
```

## Тесты

```bash
./tests/run_tests.sh
```

Скрипт собирает и запускает все примеры, сравнивает вывод с эталонами и проверяет, что неверные программы отвергаются компилятором.

## Удаление

```bash
rm -rf build build-debug
```

При установке в систему удалите `/usr/local/bin/cxi`, `/usr/local/lib/cxi` и `/usr/local/share/cxi`.

## Устранение неполадок

**`cxi: error while loading shared libraries`** — не найден рантайм. Укажите путь:

```bash
CXI_RUNTIME=/path/to/libcxi_runtime.a cxi build main.cxi
```

**`undefined reference to cxi_...`** — программа собрана без рантайма. Убедитесь, что используется `cxi build`, а не ручной вызов `g++` без `libcxi_runtime.a`.

**`g++: command not found`** — установите компилятор C++ (`sudo apt install g++`).

**Ошибка `permission denied` при сборке** — проверьте права на каталог проекта.
