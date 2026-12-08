// std/audio — playing sound files (mp3, wav, ogg, m4a, flac ...) and synthesising simple sound effects.
//
//   #add audio;
//   #addasset (sounds/);                     // optional: build the files into the program
//   music_loop("sounds/theme.mp3");
//   let jump = sound_load("sounds/jump.wav");   sound_play(jump);
//   sfx_coin();                              // generated sound effects need no files at all
//
// Playback is done by the sound player of the system, so the module has no library dependencies:
//   macOS   afplay (always installed: mp3, wav, aac, m4a, flac, ...)
//   Linux   the first one found of paplay, mpg123, ffplay, mpv, play (sox), cvlc, aplay
// Synthesised sounds are written as .wav files to a cache folder. Environment: CXI_AUDIO=off silences everything.

#include "std/common/cxi_util.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <fcntl.h>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace {

struct Sound {
    std::string path;
    double volume = 1.0, pitch = 1.0;
    double seconds = -1;
    bool synthesized = false;
};

struct Channel {
    int64_t sound = 0;       // 0 for music
    pid_t pid = -1;
    bool loop = false;
    bool music = false;
    std::string path;
    double volume = 1.0, pitch = 1.0;
};

std::mutex g_mu;
std::map<int64_t, Sound> g_sounds;
std::map<int64_t, Channel> g_channels;
int64_t g_nextSound = 1, g_nextChannel = 1;
double g_master = 1.0;
bool g_muted = false;
std::string g_backend;           // chosen player command (empty = none)
bool g_probed = false;
std::thread g_watcher;
std::atomic<bool> g_watcherOn{false};
std::map<std::string, int64_t> g_presets;
double g_musicVolume = 1.0;

bool commandExists(const std::string& cmd) {
    std::string c = "command -v " + cmd + " >/dev/null 2>&1";
    return std::system(c.c_str()) == 0;
}

std::string extOf(const std::string& p) {
    size_t d = p.find_last_of('.');
    std::string e = d == std::string::npos ? "" : p.substr(d + 1);
    for (char& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return e;
}

bool audioOff() {
    const char* e = std::getenv("CXI_AUDIO");
    return e && (std::string(e) == "off" || std::string(e) == "0" || std::string(e) == "no");
}

// Which player command can play this kind of file.
std::vector<std::string> playerFor(const std::string& ext) {
    std::vector<std::string> order;
#ifdef __APPLE__
    order = {"afplay"};
#else
    if (ext == "wav") order = {"paplay", "aplay", "play", "ffplay", "mpv", "cvlc"};
    else if (ext == "mp3") order = {"mpg123", "ffplay", "mpv", "play", "cvlc"};
    else if (ext == "ogg" || ext == "oga") order = {"paplay", "ffplay", "mpv", "play", "cvlc"};
    else if (ext == "flac") order = {"paplay", "ffplay", "mpv", "play", "cvlc"};
    else order = {"ffplay", "mpv", "cvlc", "play"};
#endif
    return order;
}

std::string pickPlayer(const std::string& ext) {
    static std::map<std::string, bool> cache;
    for (const std::string& c : playerFor(ext)) {
        auto it = cache.find(c);
        if (it == cache.end()) it = cache.emplace(c, commandExists(c)).first;
        if (it->second) return c;
    }
    return "";
}

std::vector<std::string> argvFor(const std::string& player, const std::string& path, double vol, double pitch) {
    std::vector<std::string> a;
    char b[64];
    if (player == "afplay") {
        a = {"afplay", "-v", ""};
        snprintf(b, sizeof b, "%.3f", vol); a[2] = b;
        if (std::fabs(pitch - 1.0) > 0.001) { snprintf(b, sizeof b, "%.3f", pitch); a.push_back("-r"); a.push_back(b); }
        a.push_back(path);
    } else if (player == "paplay") {
        snprintf(b, sizeof b, "--volume=%d", static_cast<int>(65536 * std::clamp(vol, 0.0, 2.0)));
        a = {"paplay", b, path};
    } else if (player == "mpg123") {
        snprintf(b, sizeof b, "%d", static_cast<int>(32768 * std::clamp(vol, 0.0, 2.0)));
        a = {"mpg123", "-q", "-f", b, path};
    } else if (player == "ffplay") {
        snprintf(b, sizeof b, "%d", static_cast<int>(100 * std::clamp(vol, 0.0, 1.0)));
        a = {"ffplay", "-nodisp", "-autoexit", "-loglevel", "quiet", "-volume", b, path};
    } else if (player == "mpv") {
        snprintf(b, sizeof b, "--volume=%d", static_cast<int>(100 * std::clamp(vol, 0.0, 1.0)));
        a = {"mpv", "--no-video", "--really-quiet", b, path};
    } else if (player == "play") {
        snprintf(b, sizeof b, "%.3f", vol);
        a = {"play", "-q", "-v", b, path};
    } else if (player == "cvlc") {
        a = {"cvlc", "--play-and-exit", "--quiet", path};
    } else {
        a = {player, "-q", path};
    }
    return a;
}

pid_t spawnPlayer(const std::string& path, double vol, double pitch) {
    if (audioOff() || g_muted) return -1;
    std::string ext = extOf(path);
    std::string player = pickPlayer(ext);
    if (player.empty()) return -1;
    g_backend = player;
    auto args = argvFor(player, path, vol * g_master, pitch);
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        int dn = open("/dev/null", O_RDWR);
        if (dn >= 0) { dup2(dn, 0); dup2(dn, 1); dup2(dn, 2); }
        std::vector<char*> av;
        for (auto& s : args) av.push_back(const_cast<char*>(s.c_str()));
        av.push_back(nullptr);
        execvp(av[0], av.data());
        _exit(127);
    }
    return pid;
}

void killChannel(Channel& c) {
    if (c.pid > 0) { kill(c.pid, SIGTERM); int st; waitpid(c.pid, &st, WNOHANG); }
    c.pid = -1;
    c.loop = false;
}

void killAllAtExit() {
    g_watcherOn = false;
    for (auto& kv : g_channels) if (kv.second.pid > 0) kill(kv.second.pid, SIGTERM);
}

void watcherLoop() {
    while (g_watcherOn) {
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        std::lock_guard<std::mutex> lk(g_mu);
        for (auto it = g_channels.begin(); it != g_channels.end();) {
            Channel& c = it->second;
            bool done = true;
            if (c.pid > 0) {
                int st = 0;
                pid_t r = waitpid(c.pid, &st, WNOHANG);
                done = (r == c.pid || r < 0);
            }
            if (done && c.loop && !audioOff() && !g_muted) {
                c.pid = spawnPlayer(c.path, c.volume, c.pitch);
                if (c.pid > 0) done = false;
            }
            if (done) it = g_channels.erase(it); else ++it;
        }
    }
}

void ensureWatcher() {
    if (!g_watcherOn.exchange(true)) {
        static bool atexitSet = false;
        if (!atexitSet) { atexitSet = true; std::atexit(killAllAtExit); }
        g_watcher = std::thread(watcherLoop);
        g_watcher.detach();
    }
}

int64_t startChannel(const std::string& path, double vol, double pitch, bool loop, bool music, int64_t sound) {
    pid_t pid = spawnPlayer(path, vol, pitch);
    Channel c;
    c.sound = sound; c.pid = pid; c.loop = loop; c.music = music; c.path = path; c.volume = vol; c.pitch = pitch;
    if (pid < 0 && !loop) return 0;
    int64_t id = g_nextChannel++;
    g_channels[id] = c;
    ensureWatcher();
    return id;
}

// ---- WAV synthesis ---------------------------------------------------------------------------------------------

std::string cacheDir() {
    const char* t = std::getenv("TMPDIR");
    std::string base = (t && *t) ? t : "/tmp";
    while (base.size() > 1 && base.back() == '/') base.pop_back();
    std::string d = base + "/cxi-audio-" + std::to_string(static_cast<long long>(getuid()));
    mkdir(d.c_str(), 0755);
    return d;
}

void writeWav(const std::string& path, const std::vector<int16_t>& pcm, int rate) {
    std::ofstream o(path, std::ios::binary | std::ios::trunc);
    auto w32 = [&](uint32_t v) { o.write(reinterpret_cast<const char*>(&v), 4); };
    auto w16 = [&](uint16_t v) { o.write(reinterpret_cast<const char*>(&v), 2); };
    uint32_t dataBytes = static_cast<uint32_t>(pcm.size() * 2);
    o.write("RIFF", 4); w32(36 + dataBytes); o.write("WAVE", 4);
    o.write("fmt ", 4); w32(16); w16(1); w16(1); w32(static_cast<uint32_t>(rate)); w32(static_cast<uint32_t>(rate * 2)); w16(2); w16(16);
    o.write("data", 4); w32(dataBytes);
    o.write(reinterpret_cast<const char*>(pcm.data()), static_cast<std::streamsize>(dataBytes));
}

// wave: 0 sine, 1 square, 2 saw, 3 triangle, 4 noise
double oscillator(int wave, double phase, uint32_t& rng) {
    double p = phase - std::floor(phase);
    switch (wave) {
        case 1: return p < 0.5 ? 1.0 : -1.0;
        case 2: return 2 * p - 1;
        case 3: return 4 * std::fabs(p - 0.5) - 1;
        case 4: rng = rng * 1664525u + 1013904223u; return (static_cast<double>(rng >> 8) / 8388608.0) - 1.0;
        default: return std::sin(2 * M_PI * p);
    }
}

std::vector<int16_t> synth(int wave, double f0, double f1, double ms, double vol, double attackMs, double releaseMs, double vibrato) {
    const int rate = 44100;
    size_t n = static_cast<size_t>(std::max(1.0, ms) * rate / 1000.0);
    std::vector<int16_t> pcm(n);
    double phase = 0;
    uint32_t rng = 12345;
    for (size_t i = 0; i < n; ++i) {
        double t = static_cast<double>(i) / static_cast<double>(n);
        double f = f0 + (f1 - f0) * t;
        if (vibrato > 0) f *= 1.0 + 0.03 * vibrato * std::sin(2 * M_PI * 6.0 * static_cast<double>(i) / rate);
        phase += f / rate;
        double env = 1.0;
        double tm = static_cast<double>(i) * 1000.0 / rate;
        if (attackMs > 0 && tm < attackMs) env = tm / attackMs;
        double left = ms - tm;
        if (releaseMs > 0 && left < releaseMs) env = std::min(env, left / releaseMs);
        pcm[i] = static_cast<int16_t>(std::clamp(oscillator(wave, phase, rng) * env * vol, -1.0, 1.0) * 32000.0);
    }
    return pcm;
}

int64_t registerWav(const std::string& tag, const std::vector<int16_t>& pcm) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < pcm.size(); i += 31) { h ^= static_cast<uint16_t>(pcm[i]); h *= 1099511628211ULL; }
    h ^= pcm.size();
    char name[64];
    snprintf(name, sizeof name, "%s-%016llx.wav", tag.c_str(), static_cast<unsigned long long>(h));
    std::string path = cacheDir() + "/" + name;
    struct stat st;
    if (stat(path.c_str(), &st) != 0) writeWav(path, pcm, 44100);
    Sound s;
    s.path = path; s.synthesized = true; s.seconds = static_cast<double>(pcm.size()) / 44100.0;
    int64_t id = g_nextSound++;
    g_sounds[id] = s;
    return id;
}

void append(std::vector<int16_t>& a, const std::vector<int16_t>& b) { a.insert(a.end(), b.begin(), b.end()); }
std::vector<int16_t> silence(double ms) { return std::vector<int16_t>(static_cast<size_t>(ms * 44.1), 0); }

int64_t preset(const std::string& name) {
    auto it = g_presets.find(name);
    if (it != g_presets.end() && g_sounds.count(it->second)) return it->second;
    std::vector<int16_t> pcm;
    if (name == "coin") { pcm = synth(1, 988, 988, 70, 0.35, 2, 20, 0); append(pcm, synth(1, 1319, 1319, 260, 0.35, 2, 200, 0)); }
    else if (name == "jump") pcm = synth(1, 260, 620, 170, 0.35, 5, 60, 0);
    else if (name == "hit") { pcm = synth(4, 0, 0, 160, 0.5, 1, 140, 0); }
    else if (name == "explosion") { pcm = synth(4, 0, 0, 700, 0.6, 1, 650, 0); }
    else if (name == "powerup") { for (double f : {392.0, 523.0, 659.0, 784.0, 1046.0}) append(pcm, synth(2, f, f, 70, 0.3, 2, 20, 0)); }
    else if (name == "laser") pcm = synth(2, 1400, 180, 200, 0.3, 2, 80, 0);
    else if (name == "click") pcm = synth(1, 1800, 1200, 35, 0.3, 1, 20, 0);
    else if (name == "win") { for (double f : {523.0, 659.0, 784.0}) append(pcm, synth(3, f, f, 130, 0.4, 3, 40, 0)); append(pcm, synth(3, 1046, 1046, 420, 0.4, 3, 300, 0)); }
    else if (name == "lose") { for (double f : {392.0, 349.0, 311.0}) append(pcm, synth(3, f, f, 170, 0.4, 3, 60, 0)); append(pcm, synth(3, 262, 220, 500, 0.4, 3, 400, 1)); }
    else if (name == "blip") pcm = synth(1, 700, 700, 50, 0.25, 1, 30, 0);
    else if (name == "step") pcm = synth(4, 0, 0, 45, 0.18, 1, 40, 0);
    else if (name == "splash") { pcm = synth(4, 0, 0, 380, 0.25, 40, 330, 0); }
    else pcm = synth(0, 440, 440, 120, 0.3, 3, 30, 0);
    int64_t id = registerWav(name, pcm);
    g_presets[name] = id;
    return id;
}

int64_t playSound(int64_t id, double vol, bool loop) {
    auto it = g_sounds.find(id);
    if (it == g_sounds.end()) { cxi_raise_cstr(("invalid sound id " + std::to_string(id)).c_str()); return 0; }
    return startChannel(it->second.path, it->second.volume * vol, it->second.pitch, loop, false, id);
}

}  // namespace

extern "C" {

// Is there a way to play sound on this computer?
cxbool cxi_audio_audio_available() { std::lock_guard<std::mutex> lk(g_mu); if (audioOff()) return 0; return !pickPlayer("wav").empty() || !pickPlayer("mp3").empty(); }
// The name of the player program in use ("afplay", "mpg123", ... or "none").
CxiStr* cxi_audio_audio_backend() { std::lock_guard<std::mutex> lk(g_mu); std::string p = pickPlayer("mp3"); if (p.empty()) p = pickPlayer("wav"); return cxi_str_of(audioOff() ? "off" : (p.empty() ? "none" : p)); }
// Master volume 0..1 (applies to sounds started afterwards).
void cxi_audio_audio_master_volume(double v) { std::lock_guard<std::mutex> lk(g_mu); g_master = std::clamp(v, 0.0, 2.0); }
void cxi_audio_audio_mute(cxbool m) { std::lock_guard<std::mutex> lk(g_mu); g_muted = m != 0; if (g_muted) for (auto& kv : g_channels) killChannel(kv.second); }
void cxi_audio_audio_stop_all() { std::lock_guard<std::mutex> lk(g_mu); for (auto& kv : g_channels) killChannel(kv.second); g_channels.clear(); }

// Loads a sound file (any format the system player knows). Raises an error if the file cannot be found.
int64_t cxi_audio_sound_load(CxiStr* path) {
    std::string n = cxi_path_of(path), p = cxi_asset_resolve(n);
    struct stat st;
    if (stat(p.c_str(), &st) != 0) { cxi_raise_cstr(("cannot load sound (file not found): " + n).c_str()); return 0; }
    std::lock_guard<std::mutex> lk(g_mu);
    Sound s; s.path = p;
    if (extOf(p) == "wav" && st.st_size > 44) s.seconds = static_cast<double>(st.st_size - 44) / 88200.0;
    int64_t id = g_nextSound++;
    g_sounds[id] = s;
    return id;
}
void cxi_audio_sound_destroy(int64_t id) { std::lock_guard<std::mutex> lk(g_mu); for (auto& kv : g_channels) if (kv.second.sound == id) killChannel(kv.second); g_sounds.erase(id); }
// Starts a sound; returns a channel number (0 when nothing could be played).
int64_t cxi_audio_sound_play(int64_t id) { std::lock_guard<std::mutex> lk(g_mu); return playSound(id, 1.0, false); }
int64_t cxi_audio_sound_play_volume(int64_t id, double volume) { std::lock_guard<std::mutex> lk(g_mu); return playSound(id, volume, false); }
int64_t cxi_audio_sound_loop(int64_t id) { std::lock_guard<std::mutex> lk(g_mu); return playSound(id, 1.0, true); }
void cxi_audio_sound_stop(int64_t id) { std::lock_guard<std::mutex> lk(g_mu); for (auto& kv : g_channels) if (kv.second.sound == id) killChannel(kv.second); }
void cxi_audio_channel_stop(int64_t ch) { std::lock_guard<std::mutex> lk(g_mu); auto it = g_channels.find(ch); if (it != g_channels.end()) killChannel(it->second); }
cxbool cxi_audio_channel_playing(int64_t ch) { std::lock_guard<std::mutex> lk(g_mu); auto it = g_channels.find(ch); return it != g_channels.end() && (it->second.pid > 0 || it->second.loop) ? 1 : 0; }
cxbool cxi_audio_sound_playing(int64_t id) { std::lock_guard<std::mutex> lk(g_mu); for (auto& kv : g_channels) if (kv.second.sound == id && (kv.second.pid > 0 || kv.second.loop)) return 1; return 0; }
void cxi_audio_sound_volume(int64_t id, double v) { std::lock_guard<std::mutex> lk(g_mu); auto it = g_sounds.find(id); if (it != g_sounds.end()) it->second.volume = std::clamp(v, 0.0, 2.0); }
// Playback speed (macOS afplay only; other players ignore it).
void cxi_audio_sound_pitch(int64_t id, double rate) { std::lock_guard<std::mutex> lk(g_mu); auto it = g_sounds.find(id); if (it != g_sounds.end()) it->second.pitch = std::clamp(rate, 0.25, 4.0); }
// Length in seconds when known (wav and generated sounds), otherwise -1.
double cxi_audio_sound_length(int64_t id) { std::lock_guard<std::mutex> lk(g_mu); auto it = g_sounds.find(id); return it == g_sounds.end() ? -1.0 : it->second.seconds; }
// Plays a file once without keeping a handle.
void cxi_audio_play_file(CxiStr* path) { int64_t id = cxi_audio_sound_load(path); if (id) { std::lock_guard<std::mutex> lk(g_mu); playSound(id, 1.0, false); } }

// ---- background music: one track at a time -------------------------------------------------------------------
void cxi_audio_music_play(CxiStr* path) {
    std::string n = cxi_path_of(path), p = cxi_asset_resolve(n);
    struct stat st;
    if (stat(p.c_str(), &st) != 0) { cxi_raise_cstr(("cannot load music (file not found): " + n).c_str()); return; }
    std::lock_guard<std::mutex> lk(g_mu);
    for (auto& kv : g_channels) if (kv.second.music) killChannel(kv.second);
    startChannel(p, g_musicVolume, 1.0, false, true, 0);
}
void cxi_audio_music_loop(CxiStr* path) {
    std::string n = cxi_path_of(path), p = cxi_asset_resolve(n);
    struct stat st;
    if (stat(p.c_str(), &st) != 0) { cxi_raise_cstr(("cannot load music (file not found): " + n).c_str()); return; }
    std::lock_guard<std::mutex> lk(g_mu);
    for (auto& kv : g_channels) if (kv.second.music) killChannel(kv.second);
    startChannel(p, g_musicVolume, 1.0, true, true, 0);
}
void cxi_audio_music_stop() { std::lock_guard<std::mutex> lk(g_mu); for (auto& kv : g_channels) if (kv.second.music) killChannel(kv.second); }
cxbool cxi_audio_music_playing() { std::lock_guard<std::mutex> lk(g_mu); for (auto& kv : g_channels) if (kv.second.music && (kv.second.pid > 0 || kv.second.loop)) return 1; return 0; }
// Volume for music started afterwards (0..1).
void cxi_audio_music_volume(double v) { std::lock_guard<std::mutex> lk(g_mu); g_musicVolume = std::clamp(v, 0.0, 2.0); }

// ---- synthesised sounds --------------------------------------------------------------------------------------
// wave: 0 sine, 1 square, 2 saw, 3 triangle, 4 noise. The frequency slides from f0 to f1 over the duration.
int64_t cxi_audio_sound_synth(int64_t wave, double f0, double f1, double ms, double volume, double attack_ms, double release_ms) {
    std::lock_guard<std::mutex> lk(g_mu);
    char tag[48]; snprintf(tag, sizeof tag, "syn%d", static_cast<int>(wave));
    return registerWav(tag, synth(static_cast<int>(wave), f0, f1, ms, std::clamp(volume, 0.0, 1.0), attack_ms, release_ms, 0));
}
int64_t cxi_audio_sound_tone(double freq, double ms, double volume) { std::lock_guard<std::mutex> lk(g_mu); return registerWav("tone", synth(0, freq, freq, ms, std::clamp(volume, 0.0, 1.0), 4, std::min(ms / 3, 40.0), 0)); }
int64_t cxi_audio_sound_noise(double ms, double volume) { std::lock_guard<std::mutex> lk(g_mu); return registerWav("noise", synth(4, 0, 0, ms, std::clamp(volume, 0.0, 1.0), 2, ms / 2, 0)); }
// A melody: a list of frequencies in Hz (0 = a pause), every note lasts note_ms.
int64_t cxi_audio_sound_melody(CxF64List freqs, double note_ms, int64_t wave, double volume) {
    std::vector<int16_t> pcm;
    for (double f : cxu::floatsOf(freqs)) { if (f <= 0) append(pcm, silence(note_ms)); else append(pcm, synth(static_cast<int>(wave), f, f, note_ms, std::clamp(volume, 0.0, 1.0), 4, std::min(note_ms / 3, 50.0), 0)); }
    std::lock_guard<std::mutex> lk(g_mu);
    return registerWav("melody", pcm);
}
// Frequency of a musical note: note_freq(69) = 440 (A4); 60 is middle C (MIDI numbers).
double cxi_audio_note_freq(int64_t midi) { return 440.0 * std::pow(2.0, (static_cast<double>(midi) - 69.0) / 12.0); }
// Writes a synthesised or loaded .wav sound to a file.
void cxi_audio_sound_save(int64_t id, CxiStr* path) {
    std::lock_guard<std::mutex> lk(g_mu);
    auto it = g_sounds.find(id);
    if (it == g_sounds.end()) { cxi_raise_cstr("invalid sound id"); return; }
    std::ifstream in(it->second.path, std::ios::binary);
    std::ofstream out(cxi_path_of(path), std::ios::binary | std::ios::trunc);
    out << in.rdbuf();
}

// Ready-made effects: generated on first use, then cached. They play at once.
void cxi_audio_sfx_coin() { std::lock_guard<std::mutex> lk(g_mu); playSound(preset("coin"), 1.0, false); }
void cxi_audio_sfx_jump() { std::lock_guard<std::mutex> lk(g_mu); playSound(preset("jump"), 1.0, false); }
void cxi_audio_sfx_hit() { std::lock_guard<std::mutex> lk(g_mu); playSound(preset("hit"), 1.0, false); }
void cxi_audio_sfx_explosion() { std::lock_guard<std::mutex> lk(g_mu); playSound(preset("explosion"), 1.0, false); }
void cxi_audio_sfx_powerup() { std::lock_guard<std::mutex> lk(g_mu); playSound(preset("powerup"), 1.0, false); }
void cxi_audio_sfx_laser() { std::lock_guard<std::mutex> lk(g_mu); playSound(preset("laser"), 1.0, false); }
void cxi_audio_sfx_click() { std::lock_guard<std::mutex> lk(g_mu); playSound(preset("click"), 1.0, false); }
void cxi_audio_sfx_win() { std::lock_guard<std::mutex> lk(g_mu); playSound(preset("win"), 1.0, false); }
void cxi_audio_sfx_lose() { std::lock_guard<std::mutex> lk(g_mu); playSound(preset("lose"), 1.0, false); }
void cxi_audio_sfx_blip() { std::lock_guard<std::mutex> lk(g_mu); playSound(preset("blip"), 1.0, false); }
void cxi_audio_sfx_step() { std::lock_guard<std::mutex> lk(g_mu); playSound(preset("step"), 1.0, false); }
void cxi_audio_sfx_splash() { std::lock_guard<std::mutex> lk(g_mu); playSound(preset("splash"), 1.0, false); }
// The same effects as sounds you can keep: sfx("coin") -> sound id.
int64_t cxi_audio_sfx(CxiStr* name) { std::lock_guard<std::mutex> lk(g_mu); return preset(cxi_path_of(name)); }

}
