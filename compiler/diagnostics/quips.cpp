#include "compiler/diagnostics/quips.h"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <sys/stat.h>
#include <vector>

#include "compiler/diagnostics/diagnostics.h"

namespace cxi {

namespace {

bool g_enabled = true;
bool g_envRead = false;

using Pool = std::vector<const char*>;

const Pool kSyntax = {
    R"(I am a C++20 compiler, not a psychic. Put a `;` right there.)",
    R"(We both know a closing bracket belongs here. Don't make this awkward.)",
    R"(I read your code left-to-right, and right here my brain officially melted.)",
    R"(Bold syntax choice. Completely illegal in C Xi, though.)",
    R"(Did your cat walk across the keyboard, or is this an experimental feature?)",
    R"(I looked at this token, looked at my AST, and we both sighed.)",
    R"(You forgot a semicolon. Classic. Honestly, I expected better.)",
    R"(My lexer didn't go to college for this kind of punctuation.)",
};

const Pool kType = {
    R"(JavaScript would allow this and create a monster. Fortunately, I have standards.)",
    R"(I didn't spend millions of CPU cycles on static typing just for you to mix `str` and `i64`.)",
    R"(Nice try, but those two types are not even remotely related.)",
    R"(You're trying to fit a square peg into an x86-64 register.)",
    R"(One of these variables is lying about its type, and I'm about to snitch.)",
    R"(Cast it with `as` like a civilized programmer, please.)",
    R"(I'm a strongly typed language. This feels like a personal attack.)",
    R"(Incompatible types. Even my optimizer refuses to touch this.)",
};

const Pool kUndefined = {
    R"(I searched every scope, every file, and under the couch. This identifier does not exist.)",
    R"(Are you inventing variable names on the fly now?)",
    R"(You're trying to use a variable before it was even born.)",
};

const Pool kUnused = {
    R"(You declared this variable, gave it a home in memory, and never called it. Monster.)",
    R"(Dead code detected. I'm deleting it to save us both the embarrassment.)",
};

const Pool kShadow = {
    R"(Shadowing a variable like that? Spicy, risky, and right now—broken.)",
};

const Pool kFfi = {
    R"(I tried parsing that C++ header without wrappers, and even I got a headache.)",
    R"(Template wizardry detected in C++ header. I'm a compiler, not Gandalf.)",
    R"(I looked for that library, and the linker laughed in my face.)",
    R"(C++ name mangling won this round. Wrap that function in `extern "C"`.)",
    R"(You promised the linker this function existed. You lied.)",
    R"(Macro magic in that `.h` file is way above my pay grade.)",
};

const Pool kAssets = {
    R"(I tried loading that texture, and it literally doesn't exist. Check `assets/`.)",
    R"(Progressive JPEG? What is this, 1998? Save it as baseline.)",
    R"(Your 3D mesh has weird geometry. Even Blinn-Phong lighting can't save it.)",
};

const Pool kRepeat = {
    R"(Same error, same line. Maybe take a sip of water and look again?)",
    R"(We've been staring at this exact bug for three builds now. I believe in you.)",
};

const Pool kMeta = {
    R"(Somewhere, a C++ compiler is laughing at both of us right now.)",
    R"(I'm literally written in C++20, and even I think you're overcomplicating this.)",
    R"(Task failed successfully. Just kidding, fix the line below first.)",
};

const Pool kSuccess = {
    R"(Warning: Your code compiles, which honestly surprises both of us.)",
    R"(Zero errors! Wait... did you actually write tests, or did we just get lucky?)",
    R"(Compiled cleanly. Go touch some grass, you earned it.)",
    R"(Binary generated. If it crashes at runtime, we never had this conversation.)",
    R"(Look at you, writing native x86-64 software in a language with a Greek letter.)",
};

const Pool kModule = {
    R"(I looked for that library, and the linker laughed in my face.)",
    R"(I searched every scope, every file, and under the couch. This identifier does not exist.)",
};

size_t hashOf(const std::string& s) { return std::hash<std::string>{}(s); }

bool has(const std::string& hay, const char* needle) { return hay.find(needle) != std::string::npos; }

const char* pick(const Pool& p, size_t h) { return p[h % p.size()]; }

} // namespace

bool quipsEnabled() {
    if (!g_envRead) {
        g_envRead = true;
        if (const char* e = std::getenv("CXI_QUIPS")) {
            std::string v = e;
            if (v == "0" || v == "off" || v == "no" || v == "false") g_enabled = false;
        }
    }
    return g_enabled;
}

void setQuipsEnabled(bool on) { g_envRead = true; g_enabled = on; }

std::string quipFor(const Diagnostic& d, int repeat) {
    if (!quipsEnabled() || d.severity != Severity::Error) return "";
    size_t h = hashOf(d.code + d.message + std::to_string(d.loc.line));
    if (repeat >= 2) return pick(kRepeat, static_cast<size_t>(repeat >= 3 ? 1 : 0));
    const std::string& c = d.code;
    const std::string& m = d.message;
    if (c == "E0001" || c == "E0002") return pick(kSyntax, h);
    if (has(m, "texture") || has(m, "mesh") || has(m, "asset") || has(m, "image") || has(m, "model"))
        return pick(kAssets, h);
    if (has(m, "#addc") || has(m, "#addcpp") || has(m, "#link") || has(m, "header") || has(m, "extern") ||
        has(m, "library") || has(m, "shim") || has(m, "linker") || has(m, "undefined reference"))
        return pick(kFfi, h);
    if (c == "E0012" || c == "E0013" || c == "E0053" || c == "E0054" || c == "E0038") return pick(kUndefined, h);
    if (c == "E0022" || c == "E0023" || c == "E0019") return pick(kShadow, h);
    if (c == "E0050") return pick(kUnused, h);
    if (c == "E0020" || c == "E0042" || c == "E0044" || c == "E0046" || c == "E0047" || c == "E0051" ||
        (c >= "E0056" && c <= "E0066") || c == "E0025" || c == "E0063" || c == "E0064" || c == "E0014")
        return pick(kType, h);
    if (c >= "E0101" && c <= "E0110") return pick(kModule, h);
    // A little randomness for everything else: meta quips or a type quip.
    if (h % 3 == 0) return pick(kType, h / 7);
    return pick(kMeta, h);
}

std::string successQuip() {
    if (!quipsEnabled()) return "";
    auto t = std::chrono::system_clock::now().time_since_epoch().count();
    return pick(kSuccess, static_cast<size_t>(t / 1000003));
}

namespace {
const char* kLast = ".cxi-build/.last_error";
}

int noteRepeatedError(const std::string& key) {
    std::string prev;
    int count = 0;
    {
        std::ifstream in(kLast);
        if (in) { std::getline(in, prev); in >> count; }
    }
    int now = (prev == key) ? count + 1 : 1;
    ::mkdir(".cxi-build", 0755);
    std::ofstream out(kLast, std::ios::trunc);
    if (out) out << key << "\n" << now << "\n";
    return now;
}

void clearRepeatedError() { std::remove(kLast); }

} // namespace cxi
