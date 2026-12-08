#!/usr/bin/env python3
"""Generates C Xi signature tables (and no-GUI stubs) from annotated C++ sources.

Usage: python3 tools/gen_sigs.py

Reads the modules listed in MODULES. A function is exported to C Xi when its
definition starts at column 0 like

    double cxi_gui_get_value(int64_t id) { ... }

The C Xi name is the part after the module prefix. C types map to C Xi types
through TYPES. Lines of the form `// const NAME: type = value` become constants.
Writes compiler/semantic/stdlib_<module>.inc and, for modules with a stub file,
the no-dependency fallback implementation.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

TYPES = {
    "int64_t": "i64", "double": "f64", "cxbool": "bool", "cxchar": "char", "CxiStr*": "str",
    "CxFn0": "fn()", "CxFnI": "fn(i64)", "CxFnF": "fn(f64)", "CxFnII": "fn(i64, i64)", "CxStrList": "list<str>", "CxF64List": "list<f64>",
    "CxIntList": "list<i64>", "void": None,
    "CxFnShade": "fn(f64, f64, f64, f64, f64) -> i64", "CxFnPost": "fn(i64, f64, f64, f64) -> i64", "CxFnScreen": "fn(f64, f64) -> i64",
    "CxFnFFF": "fn(f64, f64, f64) -> f64", "CxFnPair": "fn(i64, i64)", "CxFnFF": "fn(f64, f64)", "CxFnIF": "fn(i64, f64)",
    "CxFnRet": "fn() -> i64", "CxFnIRet": "fn(i64) -> i64", "CxFnFR": "fn(f64) -> f64",
}

MODULES = {
    "gui": {"sources": ["std/gui/gui_part5.inc"], "prefix": "cxi_gui_", "skip": {"canvas_pixels", "canvas_dirty", "write_png", "has_window", "add_frame_hook"},
            "stub": "std/gui/gui_stub.cpp", "stub_msg": "CXI_GUI_MISSING_MSG"},
    "keyboards": {"sources": ["std/keyboards/keyboards.cpp"], "prefix": "cxi_keyboards_", "skip": {"feed", "set_probe"}, "alias": ["keyboard"], "stub": None, "stub_msg": ""},
    "assets": {"sources": ["std/core/assets.cpp"], "prefix": "cxi_assets_", "skip": set(), "stub": None, "stub_msg": ""},
    "3d": {"sources": ["std/3d/3d.cpp", "std/3d/3d_fx_api.inc"], "prefix": "cxi_3d_", "skip": set(), "stub": None, "stub_msg": ""},
}

for _key, _mod, _dir, _pre in [
    ("core_more", "core", "core", "cxi_cm_"),
    ("math_more", "math", "math", "cxi_mm_"),
    ("text_more", "text", "text", "cxi_tm_"),
    ("file_more", "file", "file", "cxi_fm_"),
    ("time_more", "time", "time", "cxi_tim_"),
    ("system_more", "system", "system", "cxi_sm_"),
    ("array_more", "array", "array", "cxi_am_"),
    ("color", "color", "color", "cxi_color_"),
    ("audio", "audio", "audio", "cxi_audio_"),
    ("assets_core", "core", "core", "cxi_assets_"),
    ("game2d", "game2d", "game2d", "cxi_g2_"),
]:
    _base = "std/%s/%s" % (_dir, _key)
    _srcs = [_base + ".cpp", _base + "_gen.cpp"] if _key != "assets_core" else ["std/core/assets.cpp"]
    MODULES[_key] = {"module": _mod, "sources": _srcs, "prefix": _pre, "skip": set(), "stub": None, "stub_msg": ""}

MISSING_MSG_BLOCK = """#ifdef __APPLE__
#define CXI_GUI_MISSING_MSG "GUI is not available in this build. On macOS rebuild without -DCXI_GUI=OFF (see the 'macOS' section of README.md)"
#else
#define CXI_GUI_MISSING_MSG "GUI is not available: this runtime was built without X11/Cairo (install libx11-dev libcairo2-dev and rebuild)"
#endif
"""

SIG = re.compile(r"^(?P<ret>[A-Za-z_0-9]+\*?)\s+(?P<sym>cxi_[A-Za-z_0-9]+)\((?P<args>[^)]*)\)\s*\{")


def parse_args(args):
    out = []
    args = args.strip()
    if not args or args == "void":
        return out
    for a in args.split(","):
        a = a.strip()
        m = re.match(r"^(.*?)([A-Za-z_0-9]+)$", a)
        t = m.group(1).strip().replace(" *", "*")
        if t not in TYPES:
            raise SystemExit("unsupported parameter type '%s' in (%s)" % (t, args))
        out.append(t)
    return out


def main():
    for mod, cfg in MODULES.items():
        lines, consts, funcs = [], [], []
        existing = [s for s in cfg["sources"] if os.path.exists(os.path.join(ROOT, s))]
        if not existing:
            continue
        for src in existing:
            for line in open(os.path.join(ROOT, src), encoding="utf-8"):
                line = line.rstrip("\n")
                m = re.match(r"^// (const \w+: \w+ = .*)$", line)
                if m:
                    consts.append(m.group(1))
                    continue
                m = SIG.match(line)
                if not m or not m.group("sym").startswith(cfg["prefix"]):
                    continue
                name = m.group("sym")[len(cfg["prefix"]):].split("__")[0]   # "to_int__f64" -> to_int (an overload)
                if name in cfg["skip"]:
                    continue
                ret = m.group("ret").replace(" *", "*")
                if ret not in TYPES:
                    raise SystemExit("unsupported return type '%s' for %s" % (ret, m.group("sym")))
                if any(f[1] == m.group("sym") for f in funcs):
                    continue   # the same function defined in two #ifdef branches (X11 / Cocoa)
                funcs.append((name, m.group("sym"), parse_args(m.group("args")), ret))
        for name, sym, params, ret in funcs:
            sig = "%s(%s)" % (name, ", ".join(TYPES[p] for p in params))
            if TYPES[ret]:
                sig += " -> " + TYPES[ret]
            lines.append("%s = %s" % (sig, sym))
        lines.extend(cfg.get('extra', []))
        lines.extend(consts)
        out = os.path.join(ROOT, "compiler/semantic/stdlib_%s.inc" % mod)
        modname = cfg.get("module", mod)
        with open(out, "w", encoding="utf-8") as f:
            f.write("// Generated by tools/gen_sigs.py - do not edit.\n{\"%s\", R\"(\n" % modname)
            f.write("\n".join(lines))
            f.write("\n)\"},\n")
            for alias in cfg.get("alias", []):
                f.write("{\"%s\", R\"(\n" % alias)
                f.write("\n".join(lines))
                f.write("\n)\"},\n")
        print("%s: %d functions, %d constants" % (mod, len(funcs), len(consts)))
        if cfg["stub"]:
            stub = os.path.join(ROOT, cfg["stub"])
            with open(stub, "w", encoding="utf-8") as f:
                f.write("// Generated by tools/gen_sigs.py - fallback used when the %s dependencies are missing.\n" % mod)
                f.write('#include "runtime/cxi_internal.h"\n#include <cstdint>\n\n')
                f.write("typedef int32_t cxbool;\ntypedef int32_t cxchar;\ntypedef void* CxFn0;\ntypedef void* CxFnI;\n")
                f.write("typedef void* CxFnF;\ntypedef void* CxFnII;\ntypedef void* CxStrList;\ntypedef void* CxF64List;\ntypedef void* CxIntList;\n\n")
                f.write(MISSING_MSG_BLOCK)
                f.write('static void unavailable() { cxi_raise_cstr(%s); }\n\nextern "C" {\n\n' % cfg["stub_msg"])
                for name, sym, params, ret in funcs:
                    plist = ", ".join("%s a%d" % (p, i) for i, p in enumerate(params)) or "void"
                    body = "unavailable();" + ("" if ret == "void" else (" return nullptr;" if ret.endswith("*") or ret.startswith("CxFn") or ret.endswith("List") else " return 0;"))
                    if name == "gui_available":
                        body = "return 0;"
                    f.write("%s %s(%s) { %s }\n" % (ret, sym, plist, body))
                f.write("\nuint32_t* cxi_gui_canvas_pixels(int64_t, int*, int*, int*) { return nullptr; }\n")
                f.write("void cxi_gui_add_frame_hook(void (*)(double)) { cxi_raise_cstr(%s); }\nint cxi_gui_has_window(void) { return 0; }\n" % cfg["stub_msg"] + "void cxi_gui_canvas_dirty(int64_t) {}\nbool cxi_gui_write_png(const uint32_t*, int, int, const char*) { return false; }\n\n}\n")


if __name__ == "__main__":
    main()
