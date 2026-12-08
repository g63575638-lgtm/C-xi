// std/thread — threads, mutexes, counters, parallel loops.

#include "runtime/cxi_internal.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace {

std::mutex g_tableLock;
std::map<int64_t, std::unique_ptr<std::thread>> g_threads;
std::map<int64_t, std::unique_ptr<std::recursive_mutex>> g_mutexes;
std::map<int64_t, std::unique_ptr<std::atomic<int64_t>>> g_counters;
int64_t g_nextId = 1;

typedef void (*Fn0)();
typedef void (*Fn1)(int64_t);

} // namespace

extern "C" {

int64_t cxi_thread_spawn(void* fn) {
    std::lock_guard<std::mutex> g(g_tableLock);
    int64_t id = g_nextId++;
    g_threads[id] = std::make_unique<std::thread>([fn]() { reinterpret_cast<Fn0>(fn)(); });
    return id;
}

int64_t cxi_thread_spawn_arg(void* fn, int64_t arg) {
    std::lock_guard<std::mutex> g(g_tableLock);
    int64_t id = g_nextId++;
    g_threads[id] = std::make_unique<std::thread>([fn, arg]() { reinterpret_cast<Fn1>(fn)(arg); });
    return id;
}

void cxi_thread_join(int64_t id) {
    std::unique_ptr<std::thread> t;
    {
        std::lock_guard<std::mutex> g(g_tableLock);
        auto it = g_threads.find(id);
        if (it == g_threads.end()) return;
        t = std::move(it->second);
        g_threads.erase(it);
    }
    if (t && t->joinable()) t->join();
}

void cxi_thread_join_all() {
    std::vector<int64_t> ids;
    {
        std::lock_guard<std::mutex> g(g_tableLock);
        for (auto& kv : g_threads) ids.push_back(kv.first);
    }
    for (int64_t id : ids) cxi_thread_join(id);
}

int64_t cxi_thread_id() {
    return static_cast<int64_t>(std::hash<std::thread::id>()(std::this_thread::get_id()) & 0x7FFFFFFF);
}

void cxi_thread_yield() { std::this_thread::yield(); }

int64_t cxi_mutex_new() {
    std::lock_guard<std::mutex> g(g_tableLock);
    int64_t id = g_nextId++;
    g_mutexes[id] = std::make_unique<std::recursive_mutex>();
    return id;
}

static std::recursive_mutex* mtx(int64_t id) {
    std::lock_guard<std::mutex> g(g_tableLock);
    auto it = g_mutexes.find(id);
    return it == g_mutexes.end() ? nullptr : it->second.get();
}

void cxi_mutex_lock(int64_t id) { if (auto* m = mtx(id)) m->lock(); else cxi_raise_cstr("invalid mutex"); }
void cxi_mutex_unlock(int64_t id) { if (auto* m = mtx(id)) m->unlock(); }
int32_t cxi_mutex_try_lock(int64_t id) { auto* m = mtx(id); return m && m->try_lock() ? 1 : 0; }

int64_t cxi_counter_new(int64_t initial) {
    std::lock_guard<std::mutex> g(g_tableLock);
    int64_t id = g_nextId++;
    g_counters[id] = std::make_unique<std::atomic<int64_t>>(initial);
    return id;
}

static std::atomic<int64_t>* ctr(int64_t id) {
    std::lock_guard<std::mutex> g(g_tableLock);
    auto it = g_counters.find(id);
    return it == g_counters.end() ? nullptr : it->second.get();
}

int64_t cxi_counter_add(int64_t id, int64_t n) {
    auto* c = ctr(id);
    if (!c) { cxi_raise_cstr("invalid counter"); return 0; }
    return c->fetch_add(n) + n;
}
int64_t cxi_counter_get(int64_t id) { auto* c = ctr(id); return c ? c->load() : 0; }
void cxi_counter_set(int64_t id, int64_t v) { if (auto* c = ctr(id)) c->store(v); }

// Runs fn(i) for i in [0, n) on up to `workers` threads.
void cxi_parallel_for(int64_t n, void* fn, int64_t workers) {
    if (n <= 0) return;
    if (workers < 1) workers = std::max<int64_t>(1, static_cast<int64_t>(std::thread::hardware_concurrency()));
    if (workers > n) workers = n;
    std::atomic<int64_t> next{0};
    std::vector<std::thread> pool;
    for (int64_t w = 0; w < workers; ++w)
        pool.emplace_back([&]() {
            for (;;) {
                int64_t i = next.fetch_add(1);
                if (i >= n) break;
                reinterpret_cast<Fn1>(fn)(i);
            }
        });
    for (auto& t : pool) t.join();
}

} // extern "C"
