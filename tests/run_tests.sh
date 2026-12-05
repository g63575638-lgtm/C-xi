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
