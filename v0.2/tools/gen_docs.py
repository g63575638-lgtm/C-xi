#!/usr/bin/env python3
"""Generates docs/api.md (the function reference) from the signature tables of the standard library."""
import re, sys, os
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
src = open(os.path.join(root, "compiler/semantic/stdlib_table.cpp")).read()
mods = {}
order = []
for m in re.finditer(r'\{"([a-z0-9_]+)",\s*R"\((.*?)\)"\}', src, re.S):
    mods.setdefault(m.group(1), []).append(m.group(2)); order.append(m.group(1))
# pull in the generated tables, which are #include'd
for inc in sorted(os.listdir(os.path.join(root, "compiler/semantic"))):
    if inc.startswith("stdlib_") and inc.endswith(".inc"):
        t = open(os.path.join(root, "compiler/semantic", inc)).read()
        for m in re.finditer(r'\{"([a-z0-9_]+)",\s*R"\((.*?)\)"\}', t, re.S):
            mods.setdefault(m.group(1), []).append(m.group(2))
            if m.group(1) not in order: order.append(m.group(1))
out = ["# Справочник функций (генерируется: `python3 tools/gen_docs.py`)\n",
       "Сигнатура: `имя(типы параметров) -> результат`. Подключение: `#add модуль;`.\n",
       "Базовые встроенные функции (`print`, `println`, `show`, `ask`, `len`, `random`, `push`/`pop` для списков и т.д.) доступны с `#add core;` и описаны в [standard-library.md](standard-library.md). Модуль `keyboard` — псевдоним `keyboards`.\n"]
seen = set()
for name in order:
    if name in seen or name == 'keyboard': continue
    seen.add(name)
    lines = []
    consts = []
    for blob in mods[name]:
        for ln in blob.strip().splitlines():
            ln = ln.strip()
            if not ln or ln.startswith("//"): continue
            if ln.startswith("const "): consts.append(ln[6:]); continue
            lines.append(ln.split(" = ")[0])
    seen_l = []
    for l in lines:
        if l not in seen_l: seen_l.append(l)
    out.append(f"\n## {name}  ({len(seen_l)} функций" + (f", {len(consts)} констант" if consts else "") + ")\n")
    out.append("```")
    out.extend(seen_l)
    out.append("```")
    if consts:
        out.append("\nКонстанты: " + ", ".join("`%s`" % c.split(" = ")[0].split(":")[0] for c in consts))
open(os.path.join(root, "docs/api.md"), "w").write("\n".join(out) + "\n")
print("docs/api.md written")
