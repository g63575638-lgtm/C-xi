# Установка и сборка

## Требования

| Компонент | Версия | Назначение |
| --- | --- | --- |
| C++ компилятор | GCC 11+ / Clang 14+ | сборка компилятора |
| CMake | 3.16+ | система сборки |
| `c++`/`g++`/`clang++` | любой из них | ассемблирование и компоновка программ C Xi |

Проверено на Debian/GCC 14 (Linux x86-64) и macOS (Intel и Apple Silicon).

### macOS

Нужны Xcode Command Line Tools: `xcode-select --install`. На MacBook с Apple Silicon
(M1/M2/M3/M4) программы C Xi собираются в формате x86-64 и запускаются через
Rosetta 2; при первом использовании установите её (один раз):

```bash
softwareupdate --install-rosetta --agree-to-license
```

`cxi` соберёт рантайм и сгенерированный код с флагом `-arch x86_64` автоматически
и предупредит, если Rosetta не установлена.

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
3. путь, вшитый при сборке (`build/libcxi_runtime.a`);
4. `libcxi_runtime.a` рядом с исполняемым файлом `cxi`;
5. `../lib/cxi/libcxi_runtime.a` относительно каталога `cxi`;
6. `/usr/local/lib/cxi/libcxi_runtime.a`, `/opt/homebrew/lib/cxi/libcxi_runtime.a`;
7. `./libcxi_runtime.a`.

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

**`C Xi runtime object not found` / `libcxi_runtime.a not found`** — компилятор
не нашёл библиотеку рантайма. В версии 0.1.1 поиск рантайма работает и на macOS
(раньше он искал файл только относительно текущего каталога). Обновитесь и
пересоберите проект: `cmake --build build -j`. Если файл удалён вручную, укажите
путь явно:

```bash
CXI_RUNTIME=/path/to/libcxi_runtime.a cxi build main.cxi
# или
cxi build main.cxi --runtime /path/to/libcxi_runtime.a
```

**`Bad CPU type in executable` (macOS, Apple Silicon)** — не установлена
Rosetta 2. Выполните один раз:

```bash
softwareupdate --install-rosetta --agree-to-license
```

**`undefined reference to cxi_...`** — программа собрана без рантайма. Убедитесь, что используется `cxi build`, а не ручной вызов `c++` без `libcxi_runtime.a`.

**`C++ toolchain not found`** — не найден ни один из компиляторов
(`c++`, `g++`, `clang++`). Установите его (`sudo apt install g++` на Linux или
`xcode-select --install` на macOS) либо задайте `CXI_CXX=/путь/к/c++`.
