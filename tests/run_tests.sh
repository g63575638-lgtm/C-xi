#!/usr/bin/env bash
# Тестовый прогон компилятора C Xi.
set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CXI="$ROOT/build/cxi"

if [ ! -x "$CXI" ]; then
    echo "cxi не собран: $CXI"
    echo "соберите проект: cmake -S . -B build && cmake --build build"
    exit 1
fi

pass=0
fail=0

echo "Положительные тесты (примеры):"
for f in "$ROOT"/examples/*.cxi; do
    name="$(basename "$f" .cxi)"
    expected="$ROOT/tests/expected/$name.out"
    actual="$("$CXI" run "$f" --quiet < /dev/null 2>/dev/null)"
    if [ "$actual" == "$(cat "$expected")" ]; then
        pass=$((pass + 1))
        echo "  ok   $name"
    else
        fail=$((fail + 1))
        echo "  FAIL $name"
        diff <(echo "$actual") "$expected" | head -20
    fi
done

echo "Тесты возможностей (tests/features: FFI, #connect, GUI без окна, 3D, клавиатура, шахматы):"
for f in "$ROOT"/tests/features/*.cxi; do
    name="$(basename "$f" .cxi)"
    actual="$(cd "$ROOT/tests/features" && CXI_GUI_HEADLESS=1 CXI_AUDIO=off "$CXI" run "$f" --quiet < /dev/null 2>/dev/null)"
    if [ "$actual" == "$(cat "$ROOT/tests/features/$name.out")" ]; then
        pass=$((pass + 1))
        echo "  ok   $name"
    else
        fail=$((fail + 1))
        echo "  FAIL $name"
        diff <(echo "$actual") "$ROOT/tests/features/$name.out" | head -20
    fi
done
rm -rf "$ROOT/tests/features/.cxi-build"

echo "Проект из нескольких файлов (cxi.project, #connect-маски, встроенные ассеты):"
actual="$(cd "$ROOT/tests/project_app" && "$CXI" run --quiet < /dev/null 2>/dev/null)"
if [ "$actual" == "$(cat "$ROOT/tests/project_app.out")" ]; then
    pass=$((pass + 1)); echo "  ok   project_app"
else
    fail=$((fail + 1)); echo "  FAIL project_app"; diff <(echo "$actual") "$ROOT/tests/project_app.out" | head -20
fi
rm -rf "$ROOT/tests/project_app/.cxi-build"

echo "Мемные сообщения об ошибках (--no-quips отключает):"
bad="$ROOT/tests/invalid/syntax_error.cxi"
if "$CXI" check "$bad" --no-color 2>&1 | grep -q "cxi says"; then
    pass=$((pass + 1)); echo "  ok   quips on"
else
    fail=$((fail + 1)); echo "  FAIL quips on"
fi
if "$CXI" check "$bad" --no-color --no-quips 2>&1 | grep -q "cxi says"; then
    fail=$((fail + 1)); echo "  FAIL quips off"
else
    pass=$((pass + 1)); echo "  ok   quips off"
fi

echo "Оптимизированная сборка (--release):"
for f in "$ROOT"/examples/hello.cxi "$ROOT"/examples/collections.cxi "$ROOT"/examples/functions.cxi; do
    name="$(basename "$f" .cxi)"
    plain="$("$CXI" run "$f" --quiet < /dev/null 2>/dev/null)"
    optimized="$("$CXI" run "$f" --quiet --release < /dev/null 2>/dev/null)"
    if [ "$plain" == "$optimized" ]; then
        pass=$((pass + 1))
        echo "  ok   $name --release"
    else
        fail=$((fail + 1))
        echo "  FAIL $name --release"
    fi
done

for f in "$ROOT"/examples/gui/chess.cxi "$ROOT"/examples/gui/app/main.cxi "$ROOT"/examples/3d/game3d.cxi "$ROOT"/examples/3d/coin_rush.cxi "$ROOT"/examples/assets/assets_demo.cxi "$ROOT"/examples/ffi/ffi_demo.cxi "$ROOT"/examples/keyboards/wasd.cxi "$ROOT"/examples/terminal/rainbow.cxi "$ROOT"/examples/3d/terrain_world.cxi "$ROOT"/examples/3d/raymarch.cxi "$ROOT"/examples/game2d/platformer.cxi "$ROOT"/examples/audio/audio_demo.cxi; do
    name="$(basename "$f" .cxi)"
    if "$CXI" check "$f" >/dev/null 2>&1; then
        pass=$((pass + 1))
        echo "  ok   check examples/$name"
    else
        fail=$((fail + 1))
        echo "  FAIL check examples/$name"
    fi
done

echo "Негативные тесты (ожидаются ошибки компиляции):"
for f in "$ROOT"/tests/invalid/*.cxi; do
    name="$(basename "$f" .cxi)"
    if "$CXI" check "$f" >/dev/null 2>&1; then
        fail=$((fail + 1))
        echo "  FAIL $name (должен был завершиться ошибкой)"
    else
        pass=$((pass + 1))
        echo "  ok   $name"
    fi
done

echo
echo "Итог: passed=$pass failed=$fail"
[ "$fail" -eq 0 ]
