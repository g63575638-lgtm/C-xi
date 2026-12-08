// std/network — HTTP (through curl) and plain TCP sockets.

#include <sys/socket.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0  // macOS: SIGPIPE is silenced with SO_NOSIGPIPE
#endif
#include "runtime/cxi_internal.h"

#include <arpa/inet.h>
#include <array>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

static std::string S(CxiStr* s) { return cxi_path_of(s); }

static std::string shq(const std::string& s) {
    std::string r = "'";
    for (char c : s) { if (c == '\'') r += "'\\''"; else r.push_back(c); }
    return r + "'";
}

static std::string run(const std::string& cmd, int* status = nullptr) {
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) { cxi_raise_cstr("cannot start curl (is it installed?)"); return ""; }
    std::string out;
    std::array<char, 8192> buf;
    size_t n;
    while ((n = fread(buf.data(), 1, buf.size(), p)) > 0) out.append(buf.data(), n);
    int st = pclose(p);
    if (status) *status = st;
    return out;
}

extern "C" {

CxiStr* cxi_net_http_get(CxiStr* url) {
    int st = 0;
    std::string r = run("curl -sSL --max-time 30 " + shq(S(url)) + " 2>/dev/null", &st);
    if (st != 0 && r.empty()) { cxi_raise_cstr(("http_get failed: " + S(url)).c_str()); return cxi_str_of(""); }
    return cxi_str_of(r);
}

CxiStr* cxi_net_http_post(CxiStr* url, CxiStr* body, CxiStr* contentType) {
    int st = 0;
    std::string ct = S(contentType).empty() ? "application/x-www-form-urlencoded" : S(contentType);
    std::string r = run("curl -sSL --max-time 30 -X POST -H " + shq("Content-Type: " + ct) + " --data-binary " +
                            shq(S(body)) + " " + shq(S(url)) + " 2>/dev/null", &st);
    if (st != 0 && r.empty()) { cxi_raise_cstr(("http_post failed: " + S(url)).c_str()); return cxi_str_of(""); }
    return cxi_str_of(r);
}

int64_t cxi_net_http_status(CxiStr* url) {
    std::string r = run("curl -sSL -o /dev/null -w '%{http_code}' --max-time 30 " + shq(S(url)) + " 2>/dev/null");
    return atoll(r.c_str());
}

int32_t cxi_net_download(CxiStr* url, CxiStr* path) {
    std::string c = "curl -sSL --max-time 300 -o " + shq(S(path)) + " " + shq(S(url)) + " 2>/dev/null";
    return ::system(c.c_str()) == 0 ? 1 : 0;
}

CxiStr* cxi_net_host_ip(CxiStr* host) {
    struct addrinfo hints = {}, *res = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(S(host).c_str(), nullptr, &hints, &res) != 0 || !res) return cxi_str_of("");
    char b[64];
    inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr, b, sizeof b);
    freeaddrinfo(res);
    return cxi_cstr_of(b);
}

int64_t cxi_net_tcp_connect(CxiStr* host, int64_t port) {
    struct addrinfo hints = {}, *res = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(S(host).c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) {
        cxi_raise_cstr("cannot resolve host"); return -1;
    }
    int fd = -1;
    for (auto* a = res; a; a = a->ai_next) {
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd < 0) continue;
        if (connect(fd, a->ai_addr, a->ai_addrlen) == 0) break;
        close(fd); fd = -1;
    }
    freeaddrinfo(res);
    if (fd < 0) { cxi_raise_cstr("cannot connect"); return -1; }
    return fd;
}

int64_t cxi_net_tcp_listen(int64_t port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { cxi_raise_cstr("cannot create socket"); return -1; }
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || listen(fd, 16) != 0) {
        close(fd); cxi_raise_cstr("cannot listen on port"); return -1;
    }
    return fd;
}

int64_t cxi_net_tcp_accept(int64_t server) {
    int fd = accept(static_cast<int>(server), nullptr, nullptr);
    return fd;
}

int64_t cxi_net_tcp_send(int64_t fd, CxiStr* data) {
    std::string t = S(data);
    size_t sent = 0;
    while (sent < t.size()) {
        ssize_t n = send(static_cast<int>(fd), t.data() + sent, t.size() - sent, MSG_NOSIGNAL);
        if (n <= 0) break;
        sent += static_cast<size_t>(n);
    }
    return static_cast<int64_t>(sent);
}

CxiStr* cxi_net_tcp_recv(int64_t fd, int64_t max) {
    if (max < 1) max = 4096;
    std::string buf(static_cast<size_t>(max), '\0');
    ssize_t n = recv(static_cast<int>(fd), buf.data(), buf.size(), 0);
    if (n < 0) n = 0;
    buf.resize(static_cast<size_t>(n));
    return cxi_str_of(buf);
}

CxiStr* cxi_net_tcp_recv_line(int64_t fd) {
    std::string line;
    char c;
    while (recv(static_cast<int>(fd), &c, 1, 0) == 1) {
        if (c == '\n') break;
        if (c != '\r') line.push_back(c);
    }
    return cxi_str_of(line);
}

void cxi_net_tcp_close(int64_t fd) { if (fd >= 0) close(static_cast<int>(fd)); }

CxiStr* cxi_net_local_ip() {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a = {};
    a.sin_family = AF_INET; a.sin_port = htons(53);
    inet_pton(AF_INET, "8.8.8.8", &a.sin_addr);
    std::string r = "127.0.0.1";
    if (fd >= 0 && connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0) {
        sockaddr_in me; socklen_t l = sizeof me;
        if (getsockname(fd, reinterpret_cast<sockaddr*>(&me), &l) == 0) { char b[64]; inet_ntop(AF_INET, &me.sin_addr, b, sizeof b); r = b; }
    }
    if (fd >= 0) close(fd);
    return cxi_str_of(r);
}

} // extern "C"
