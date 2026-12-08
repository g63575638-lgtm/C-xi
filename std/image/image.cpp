#include "std/image/image.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace cxi_image {
namespace {

// ---------------------------------------------------------------- inflate (RFC 1951) --------------------------

struct Bits {
    const uint8_t* p; size_t n, pos = 0; uint32_t buf = 0; int cnt = 0;
    bool eof = false;
    int get(int need) {
        while (cnt < need) {
            if (pos >= n) { eof = true; buf |= 0; cnt += 8; continue; }
            buf |= static_cast<uint32_t>(p[pos++]) << cnt; cnt += 8;
        }
        int v = static_cast<int>(buf & ((1u << need) - 1));
        buf >>= need; cnt -= need;
        return v;
    }
};

struct Huff {
    uint16_t count[16] = {0}, symbol[320] = {0};
    void build(const uint8_t* lens, int n) {
        std::memset(count, 0, sizeof count);
        for (int i = 0; i < n; ++i) count[lens[i]]++;
        count[0] = 0;
        uint16_t offs[16]; offs[1] = 0;
        for (int i = 1; i < 15; ++i) offs[i + 1] = static_cast<uint16_t>(offs[i] + count[i]);
        for (int i = 0; i < n; ++i) if (lens[i]) symbol[offs[lens[i]]++] = static_cast<uint16_t>(i);
    }
    int decode(Bits& b) const {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= 15; ++len) {
            code |= b.get(1);
            int c = count[len];
            if (code - c < first) return symbol[index + (code - first)];
            index += c; first += c; first <<= 1; code <<= 1;
        }
        return -1;
    }
};

bool inflate(const uint8_t* src, size_t n, std::vector<uint8_t>& out) {
    static const uint16_t lbase[] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const uint16_t lext[] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const uint16_t dbase[] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint16_t dext[] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    Bits b{src, n};
    int last;
    do {
        last = b.get(1);
        int type = b.get(2);
        if (b.eof) return false;
        if (type == 0) {
            b.buf = 0; b.cnt = 0;
            if (b.pos + 4 > n) return false;
            unsigned len = src[b.pos] | (src[b.pos + 1] << 8);
            b.pos += 4;
            if (b.pos + len > n) return false;
            out.insert(out.end(), src + b.pos, src + b.pos + len);
            b.pos += len;
        } else if (type == 1 || type == 2) {
            Huff lit, dist;
            uint8_t lens[320];
            if (type == 1) {
                int i = 0;
                for (; i < 144; ++i) lens[i] = 8;
                for (; i < 256; ++i) lens[i] = 9;
                for (; i < 280; ++i) lens[i] = 7;
                for (; i < 288; ++i) lens[i] = 8;
                lit.build(lens, 288);
                for (i = 0; i < 30; ++i) lens[i] = 5;
                dist.build(lens, 30);
            } else {
                int nlen = b.get(5) + 257, ndist = b.get(5) + 1, ncode = b.get(4) + 4;
                static const uint8_t order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
                uint8_t cl[19] = {0};
                for (int i = 0; i < ncode; ++i) cl[order[i]] = static_cast<uint8_t>(b.get(3));
                Huff clh; clh.build(cl, 19);
                int idx = 0;
                while (idx < nlen + ndist) {
                    int sym = clh.decode(b);
                    if (sym < 0 || b.eof) return false;
                    if (sym < 16) lens[idx++] = static_cast<uint8_t>(sym);
                    else {
                        int rep, val = 0;
                        if (sym == 16) { if (idx == 0) return false; val = lens[idx - 1]; rep = 3 + b.get(2); }
                        else if (sym == 17) rep = 3 + b.get(3);
                        else rep = 11 + b.get(7);
                        if (idx + rep > nlen + ndist) return false;
                        while (rep--) lens[idx++] = static_cast<uint8_t>(val);
                    }
                }
                lit.build(lens, nlen);
                dist.build(lens + nlen, ndist);
            }
            for (;;) {
                int sym = lit.decode(b);
                if (sym < 0 || b.eof) return false;
                if (sym < 256) out.push_back(static_cast<uint8_t>(sym));
                else if (sym == 256) break;
                else {
                    sym -= 257;
                    if (sym >= 29) return false;
                    int len = lbase[sym] + b.get(lext[sym]);
                    int ds = dist.decode(b);
                    if (ds < 0 || ds >= 30) return false;
                    size_t d = static_cast<size_t>(dbase[ds] + b.get(dext[ds]));
                    if (d > out.size()) return false;
                    size_t from = out.size() - d;
                    for (int i = 0; i < len; ++i) out.push_back(out[from + static_cast<size_t>(i)]);
                }
            }
        } else return false;
    } while (!last);
    return true;
}

uint32_t be32(const uint8_t* p) { return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) | (static_cast<uint32_t>(p[2]) << 8) | p[3]; }

// ---------------------------------------------------------------- PNG --------------------------------------------------------

bool decodePng(const std::vector<uint8_t>& d, Image& img, std::string& err) {
    size_t pos = 8;
    int w = 0, h = 0, depth = 0, ctype = 0, interlace = 0;
    std::vector<uint8_t> idat, plte, trns;
    while (pos + 8 <= d.size()) {
        uint32_t len = be32(&d[pos]);
        std::string type(reinterpret_cast<const char*>(&d[pos + 4]), 4);
        if (pos + 12 + len > d.size()) break;
        const uint8_t* c = &d[pos + 8];
        if (type == "IHDR") { w = static_cast<int>(be32(c)); h = static_cast<int>(be32(c + 4)); depth = c[8]; ctype = c[9]; interlace = c[12]; }
        else if (type == "PLTE") plte.assign(c, c + len);
        else if (type == "tRNS") trns.assign(c, c + len);
        else if (type == "IDAT") idat.insert(idat.end(), c, c + len);
        else if (type == "IEND") break;
        pos += 12 + len;
    }
    if (w <= 0 || h <= 0 || w > 20000 || h > 20000) { err = "bad PNG header"; return false; }
    int ch = ctype == 0 ? 1 : ctype == 2 ? 3 : ctype == 3 ? 1 : ctype == 4 ? 2 : ctype == 6 ? 4 : 0;
    if (!ch || idat.size() < 6) { err = "unsupported PNG"; return false; }
    std::vector<uint8_t> raw;
    if (!inflate(idat.data() + 2, idat.size() - 2, raw)) { err = "corrupt PNG data"; return false; }
    int bpp = std::max(1, ch * depth / 8);
    img.w = w; img.h = h;
    img.px.assign(static_cast<size_t>(w) * static_cast<size_t>(h), 0);

    auto pixelAt = [&](const std::vector<uint8_t>& row, int x) -> uint32_t {
        auto sample = [&](int idx) -> int {   // idx-th sample of the row, scaled to 8 bits
            if (depth == 8) return row[static_cast<size_t>(idx)];
            if (depth == 16) return row[static_cast<size_t>(idx) * 2];
            int perByte = 8 / depth, byte = row[static_cast<size_t>(idx / perByte)];
            int shift = 8 - depth * (idx % perByte + 1);
            return (byte >> shift) & ((1 << depth) - 1);
        };
        int r, g, b, a = 255;
        if (ctype == 3) {
            int i = sample(x);
            r = 3 * i + 2 < static_cast<int>(plte.size()) ? plte[static_cast<size_t>(3 * i)] : 0;
            g = 3 * i + 2 < static_cast<int>(plte.size()) ? plte[static_cast<size_t>(3 * i + 1)] : 0;
            b = 3 * i + 2 < static_cast<int>(plte.size()) ? plte[static_cast<size_t>(3 * i + 2)] : 0;
            if (i < static_cast<int>(trns.size())) a = trns[static_cast<size_t>(i)];
        } else if (ctype == 0 || ctype == 4) {
            int v = sample(x * ch);
            if (depth < 8) v = v * 255 / ((1 << depth) - 1);
            r = g = b = v;
            if (ctype == 4) a = sample(x * ch + 1);
        } else {
            r = sample(x * ch); g = sample(x * ch + 1); b = sample(x * ch + 2);
            if (ctype == 6) a = sample(x * ch + 3);
        }
        return (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
    };

    auto unfilter = [&](size_t& off, int pw, int ph, std::vector<std::vector<uint8_t>>& rows) -> bool {
        size_t stride = (static_cast<size_t>(pw) * static_cast<size_t>(ch) * static_cast<size_t>(depth) + 7) / 8;
        rows.assign(static_cast<size_t>(ph), std::vector<uint8_t>(stride, 0));
        for (int y = 0; y < ph; ++y) {
            if (off + 1 + stride > raw.size()) return false;
            int f = raw[off++];
            std::vector<uint8_t>& cur = rows[static_cast<size_t>(y)];
            const std::vector<uint8_t>* up = y > 0 ? &rows[static_cast<size_t>(y) - 1] : nullptr;
            for (size_t i = 0; i < stride; ++i) {
                int x = raw[off + i];
                int a = i >= static_cast<size_t>(bpp) ? cur[i - static_cast<size_t>(bpp)] : 0;
                int b = up ? (*up)[i] : 0;
                int c = (up && i >= static_cast<size_t>(bpp)) ? (*up)[i - static_cast<size_t>(bpp)] : 0;
                switch (f) {
                    case 1: x += a; break;
                    case 2: x += b; break;
                    case 3: x += (a + b) / 2; break;
                    case 4: { int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c); x += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c); break; }
                    default: break;
                }
                cur[i] = static_cast<uint8_t>(x);
            }
            off += stride;
        }
        return true;
    };

    size_t off = 0;
    if (!interlace) {
        std::vector<std::vector<uint8_t>> rows;
        if (!unfilter(off, w, h, rows)) { err = "truncated PNG"; return false; }
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) img.px[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = pixelAt(rows[static_cast<size_t>(y)], x);
    } else {
        static const int xs[7] = {0,4,0,2,0,1,0}, ys[7] = {0,0,4,0,2,0,1}, dx[7] = {8,8,4,4,2,2,1}, dy[7] = {8,8,8,4,4,2,2};
        for (int pass = 0; pass < 7; ++pass) {
            int pw = (w - xs[pass] + dx[pass] - 1) / dx[pass], ph = (h - ys[pass] + dy[pass] - 1) / dy[pass];
            if (pw <= 0 || ph <= 0) continue;
            std::vector<std::vector<uint8_t>> rows;
            if (!unfilter(off, pw, ph, rows)) { err = "truncated PNG"; return false; }
            for (int y = 0; y < ph; ++y) for (int x = 0; x < pw; ++x)
                img.px[static_cast<size_t>(ys[pass] + y * dy[pass]) * static_cast<size_t>(w) + static_cast<size_t>(xs[pass] + x * dx[pass])] = pixelAt(rows[static_cast<size_t>(y)], x);
        }
    }
    return true;
}

// ---------------------------------------------------------------- BMP / TGA / PPM ------------------------------------------------------

uint32_t le32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24); }

bool decodeBmp(const std::vector<uint8_t>& d, Image& img, std::string& err) {
    if (d.size() < 54) { err = "bad BMP"; return false; }
    uint32_t off = le32(&d[10]);
    int w = static_cast<int>(le32(&d[18])), h = static_cast<int>(le32(&d[22]));
    int bits = d[28] | (d[29] << 8);
    uint32_t comp = le32(&d[30]);
    bool flip = h > 0;
    h = std::abs(h);
    if (w <= 0 || h <= 0 || (comp != 0 && comp != 3) || (bits != 24 && bits != 32 && bits != 8)) { err = "unsupported BMP (use 24/32-bit uncompressed)"; return false; }
    img.w = w; img.h = h; img.px.assign(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    size_t stride = (static_cast<size_t>(w) * static_cast<size_t>(bits) + 31) / 32 * 4;
    for (int y = 0; y < h; ++y) {
        size_t row = off + stride * static_cast<size_t>(flip ? h - 1 - y : y);
        for (int x = 0; x < w; ++x) {
            uint32_t a = 255, r, g, b;
            if (bits == 8) {
                size_t pal = 14 + le32(&d[14]) + static_cast<size_t>(d[row + static_cast<size_t>(x)]) * 4;
                if (row + static_cast<size_t>(x) >= d.size() || pal + 3 >= d.size()) return false;
                b = d[pal]; g = d[pal + 1]; r = d[pal + 2];
            } else {
                size_t i = row + static_cast<size_t>(x) * static_cast<size_t>(bits / 8);
                if (i + 2 >= d.size()) { err = "truncated BMP"; return false; }
                b = d[i]; g = d[i + 1]; r = d[i + 2];
                if (bits == 32) { a = d[i + 3]; if (a == 0 && comp == 0) a = 255; }
            }
            img.px[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    return true;
}

bool decodeTga(const std::vector<uint8_t>& d, Image& img, std::string& err) {
    if (d.size() < 18) { err = "bad TGA"; return false; }
    int idlen = d[0], type = d[2], w = d[12] | (d[13] << 8), h = d[14] | (d[15] << 8), bits = d[16];
    bool top = (d[17] & 0x20) != 0;
    if ((type != 2 && type != 10 && type != 3) || (bits != 24 && bits != 32 && bits != 8) || w <= 0 || h <= 0) { err = "unsupported TGA"; return false; }
    int bpp = bits / 8;
    size_t pos = 18 + static_cast<size_t>(idlen);
    img.w = w; img.h = h; img.px.assign(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    size_t total = static_cast<size_t>(w) * static_cast<size_t>(h), n = 0;
    std::vector<uint32_t> flat(total);
    auto read = [&](size_t i) -> uint32_t {
        uint32_t b, g, r, a = 255;
        if (bpp == 1) { b = g = r = d[i]; }
        else { b = d[i]; g = d[i + 1]; r = d[i + 2]; if (bpp == 4) a = d[i + 3]; }
        return (a << 24) | (r << 16) | (g << 8) | b;
    };
    while (n < total) {
        if (pos >= d.size()) { err = "truncated TGA"; return false; }
        if (type == 10) {
            int hdr = d[pos++], cnt = (hdr & 0x7F) + 1;
            if (hdr & 0x80) { if (pos + static_cast<size_t>(bpp) > d.size()) return false; uint32_t v = read(pos); pos += static_cast<size_t>(bpp); for (int i = 0; i < cnt && n < total; ++i) flat[n++] = v; }
            else for (int i = 0; i < cnt && n < total; ++i) { if (pos + static_cast<size_t>(bpp) > d.size()) return false; flat[n++] = read(pos); pos += static_cast<size_t>(bpp); }
        } else { if (pos + static_cast<size_t>(bpp) > d.size()) return false; flat[n++] = read(pos); pos += static_cast<size_t>(bpp); }
    }
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
        img.px[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = flat[static_cast<size_t>(top ? y : h - 1 - y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
    return true;
}

bool decodePnm(const std::vector<uint8_t>& d, Image& img, std::string& err) {
    size_t pos = 2;
    auto num = [&]() -> int {
        while (pos < d.size() && (std::isspace(d[pos]) || d[pos] == '#')) { if (d[pos] == '#') while (pos < d.size() && d[pos] != '\n') ++pos; else ++pos; }
        int v = 0;
        while (pos < d.size() && std::isdigit(d[pos])) v = v * 10 + (d[pos++] - '0');
        return v;
    };
    char kind = static_cast<char>(d[1]);
    int w = num(), h = num(), mx = num();
    ++pos;
    int ch = kind == '6' ? 3 : 1;
    if (w <= 0 || h <= 0 || mx <= 0 || mx > 255 || pos + static_cast<size_t>(w) * static_cast<size_t>(h) * static_cast<size_t>(ch) > d.size()) { err = "bad PPM/PGM"; return false; }
    img.w = w; img.h = h; img.px.resize(static_cast<size_t>(w) * static_cast<size_t>(h));
    for (size_t i = 0; i < img.px.size(); ++i) {
        uint32_t r = d[pos + i * static_cast<size_t>(ch)], g = ch == 3 ? d[pos + i * 3 + 1] : r, b = ch == 3 ? d[pos + i * 3 + 2] : r;
        img.px[i] = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
    return true;
}

// ---------------------------------------------------------------- JPEG (baseline, sequential) --------------------------------------------

struct JHuff { uint8_t bits[17] = {0}; uint8_t vals[256] = {0}; int mincode[17], maxcode[18], valptr[17]; bool ok = false;
    void build() {
        int code = 0, k = 0;
        for (int l = 1; l <= 16; ++l) { valptr[l] = k; mincode[l] = code; code += bits[l]; k += bits[l]; maxcode[l] = bits[l] ? code - 1 : -1; code <<= 1; }
        maxcode[17] = 0x7FFFFFFF; ok = true;
    }
};

struct JComp { int id = 0, h = 1, v = 1, tq = 0, td = 0, ta = 0, pred = 0; std::vector<uint8_t> plane; int pw = 0, ph = 0; };

static const int kZig[64] = {0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};

bool decodeJpeg(const std::vector<uint8_t>& d, Image& img, std::string& err) {
    size_t pos = 2;
    uint16_t qt[4][64] = {{0}};
    JHuff dc[4], ac[4];
    std::vector<JComp> comps;
    int W = 0, H = 0, restart = 0, hmax = 1, vmax = 1;
    bool gotSof = false;
    while (pos + 4 <= d.size()) {
        if (d[pos] != 0xFF) { ++pos; continue; }
        int m = d[pos + 1];
        if (m == 0xFF || m == 0x00) { ++pos; continue; }
        pos += 2;
        if (m == 0xD8 || (m >= 0xD0 && m <= 0xD7) || m == 0x01) continue;
        if (m == 0xD9) break;
        if (pos + 2 > d.size()) break;
        size_t len = (static_cast<size_t>(d[pos]) << 8) | d[pos + 1];
        size_t end = pos + len;
        if (end > d.size()) break;
        const uint8_t* s = &d[pos + 2];
        if (m == 0xDB) {
            size_t i = 0;
            while (i < len - 2) {
                int pq = s[i] >> 4, tq = s[i] & 15; ++i;
                if (tq > 3) return false;
                for (int k = 0; k < 64; ++k) { qt[tq][kZig[k]] = pq ? static_cast<uint16_t>((s[i] << 8) | s[i + 1]) : s[i]; i += pq ? 2 : 1; }
            }
        } else if (m == 0xC4) {
            size_t i = 0;
            while (i + 17 <= len - 2) {
                int tc = s[i] >> 4, th = s[i] & 15; ++i;
                JHuff& t = tc ? ac[th & 3] : dc[th & 3];
                int total = 0;
                for (int l = 1; l <= 16; ++l) { t.bits[l] = s[i + static_cast<size_t>(l) - 1]; total += t.bits[l]; }
                i += 16;
                if (total > 256) return false;
                for (int k = 0; k < total; ++k) t.vals[k] = s[i++];
                t.build();
            }
        } else if (m == 0xC0 || m == 0xC1) {
            if (s[0] != 8) { err = "only 8-bit JPEG is supported"; return false; }
            H = (s[1] << 8) | s[2]; W = (s[3] << 8) | s[4];
            int n = s[5];
            if (n != 1 && n != 3) { err = "unsupported JPEG components"; return false; }
            comps.assign(static_cast<size_t>(n), JComp());
            for (int i = 0; i < n; ++i) {
                comps[static_cast<size_t>(i)].id = s[6 + i * 3]; comps[static_cast<size_t>(i)].h = s[7 + i * 3] >> 4; comps[static_cast<size_t>(i)].v = s[7 + i * 3] & 15; comps[static_cast<size_t>(i)].tq = s[8 + i * 3] & 3;
                hmax = std::max(hmax, comps[static_cast<size_t>(i)].h); vmax = std::max(vmax, comps[static_cast<size_t>(i)].v);
            }
            gotSof = true;
        } else if (m == 0xC2 || m == 0xC3 || (m >= 0xC5 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC)) {
            err = "progressive/lossless JPEG is not supported (re-save as baseline JPEG or PNG)";
            return false;
        } else if (m == 0xDD) { restart = (s[0] << 8) | s[1]; }
        else if (m == 0xDA) {
            if (!gotSof || W <= 0 || H <= 0) return false;
            int ns = s[0];
            for (int i = 0; i < ns; ++i) {
                int cid = s[1 + i * 2], tt = s[2 + i * 2];
                for (auto& c : comps) if (c.id == cid) { c.td = tt >> 4 & 3; c.ta = tt & 3; }
            }
            pos = end;
            int mcux = (W + 8 * hmax - 1) / (8 * hmax), mcuy = (H + 8 * vmax - 1) / (8 * vmax);
            for (auto& c : comps) { c.pw = mcux * c.h * 8; c.ph = mcuy * c.v * 8; c.plane.assign(static_cast<size_t>(c.pw) * static_cast<size_t>(c.ph), 0); }
            // entropy-coded data
            uint32_t bitbuf = 0; int bitcnt = 0;
            bool hitMarker = false;
            auto getbit = [&]() -> int {
                if (bitcnt == 0) {
                    int byte = 0;
                    if (pos < d.size() && !hitMarker) {
                        byte = d[pos++];
                        if (byte == 0xFF) { int nx = pos < d.size() ? d[pos] : 0; if (nx == 0) ++pos; else { hitMarker = true; --pos; byte = 0; } }
                    }
                    bitbuf = static_cast<uint32_t>(byte); bitcnt = 8;
                }
                --bitcnt;
                return static_cast<int>((bitbuf >> bitcnt) & 1);
            };
            auto receive = [&](int n) -> int { int v = 0; while (n--) v = (v << 1) | getbit(); return v; };
            auto extend = [](int v, int t) { return t && v < (1 << (t - 1)) ? v - (1 << t) + 1 : v; };
            auto decodeSym = [&](const JHuff& t) -> int {
                int code = 0;
                for (int l = 1; l <= 16; ++l) {
                    code = (code << 1) | getbit();
                    if (t.maxcode[l] >= 0 && code <= t.maxcode[l] && code >= t.mincode[l]) return t.vals[t.valptr[l] + code - t.mincode[l]];
                }
                return -1;
            };
            int mcuCount = 0;
            for (int my = 0; my < mcuy; ++my) for (int mx = 0; mx < mcux; ++mx) {
                if (restart && mcuCount && mcuCount % restart == 0) {
                    bitcnt = 0; hitMarker = false;
                    while (pos + 1 < d.size() && !(d[pos] == 0xFF && d[pos + 1] >= 0xD0 && d[pos + 1] <= 0xD7)) ++pos;
                    pos += 2;
                    for (auto& c : comps) c.pred = 0;
                }
                ++mcuCount;
                for (auto& c : comps) for (int by = 0; by < c.v; ++by) for (int bx = 0; bx < c.h; ++bx) {
                    int blk[64] = {0};
                    if (!dc[c.td].ok || !ac[c.ta].ok) { err = "corrupt JPEG tables"; return false; }
                    int t = decodeSym(dc[c.td]);
                    if (t < 0 || t > 15) { err = "corrupt JPEG"; return false; }
                    c.pred += extend(receive(t), t);
                    blk[0] = c.pred * qt[c.tq][0];
                    for (int k = 1; k < 64;) {
                        int rs = decodeSym(ac[c.ta]);
                        if (rs < 0) { err = "corrupt JPEG"; return false; }
                        int r = rs >> 4, sz = rs & 15;
                        if (sz == 0) { if (r == 15) { k += 16; continue; } break; }
                        k += r;
                        if (k > 63) break;
                        blk[kZig[k]] = extend(receive(sz), sz) * qt[c.tq][kZig[k]];
                        ++k;
                    }
                    // float IDCT
                    static float cosT[8][8];
                    static bool init = false;
                    if (!init) { for (int x = 0; x < 8; ++x) for (int u = 0; u < 8; ++u) cosT[x][u] = static_cast<float>(std::cos((2 * x + 1) * u * M_PI / 16) * (u == 0 ? std::sqrt(0.125) : 0.5)); init = true; }
                    float tmp[64];
                    for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) { float sum = 0; for (int u = 0; u < 8; ++u) sum += cosT[x][u] * static_cast<float>(blk[y * 8 + u]); tmp[y * 8 + x] = sum; }
                    for (int x = 0; x < 8; ++x) for (int y = 0; y < 8; ++y) {
                        float sum = 0;
                        for (int v = 0; v < 8; ++v) sum += cosT[y][v] * tmp[v * 8 + x];
                        int val = static_cast<int>(std::lround(sum + 128.0f));
                        c.plane[static_cast<size_t>((my * c.v + by) * 8 + y) * static_cast<size_t>(c.pw) + static_cast<size_t>((mx * c.h + bx) * 8 + x)] = static_cast<uint8_t>(std::clamp(val, 0, 255));
                    }
                }
            }
            img.w = W; img.h = H; img.px.assign(static_cast<size_t>(W) * static_cast<size_t>(H), 0);
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                auto sample = [&](const JComp& c) -> int {
                    int sx = x * c.h / hmax, sy = y * c.v / vmax;
                    return c.plane[static_cast<size_t>(sy) * static_cast<size_t>(c.pw) + static_cast<size_t>(sx)];
                };
                int r, g, b;
                if (comps.size() == 1) r = g = b = sample(comps[0]);
                else {
                    float Y = static_cast<float>(sample(comps[0])), cb = static_cast<float>(sample(comps[1])) - 128, cr = static_cast<float>(sample(comps[2])) - 128;
                    r = static_cast<int>(std::lround(Y + 1.402f * cr)); g = static_cast<int>(std::lround(Y - 0.344136f * cb - 0.714136f * cr)); b = static_cast<int>(std::lround(Y + 1.772f * cb));
                    r = std::clamp(r, 0, 255); g = std::clamp(g, 0, 255); b = std::clamp(b, 0, 255);
                }
                img.px[static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x)] = 0xFF000000u | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
            }
            return true;
        }
        pos = end;
    }
    err = "no image data in JPEG";
    return false;
}

uint32_t crcTable[256];
void initCrc() { static bool done = false; if (done) return; for (uint32_t n = 0; n < 256; ++n) { uint32_t c = n; for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; crcTable[n] = c; } done = true; }
uint32_t crc(const uint8_t* p, size_t n, uint32_t c = 0xFFFFFFFFu) { initCrc(); for (size_t i = 0; i < n; ++i) c = crcTable[(c ^ p[i]) & 0xFF] ^ (c >> 8); return c; }
void put32(std::vector<uint8_t>& v, uint32_t x) { v.push_back(static_cast<uint8_t>(x >> 24)); v.push_back(static_cast<uint8_t>(x >> 16)); v.push_back(static_cast<uint8_t>(x >> 8)); v.push_back(static_cast<uint8_t>(x)); }
void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    put32(out, static_cast<uint32_t>(data.size()));
    size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    put32(out, ~crc(&out[start], out.size() - start));
}

}  // namespace

bool decode(const std::vector<uint8_t>& d, Image& out, std::string& err) {
    if (d.size() > 8 && d[0] == 0x89 && d[1] == 'P' && d[2] == 'N' && d[3] == 'G') return decodePng(d, out, err);
    if (d.size() > 4 && d[0] == 0xFF && d[1] == 0xD8) return decodeJpeg(d, out, err);
    if (d.size() > 2 && d[0] == 'B' && d[1] == 'M') return decodeBmp(d, out, err);
    if (d.size() > 2 && d[0] == 'P' && (d[1] == '6' || d[1] == '5')) return decodePnm(d, out, err);
    if (d.size() > 18 && (d[2] == 2 || d[2] == 3 || d[2] == 10)) return decodeTga(d, out, err);
    err = "unknown image format (supported: PNG, JPEG, BMP, TGA, PPM)";
    return false;
}

bool load(const std::string& path, Image& out, std::string& err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { err = "cannot open " + path; return false; }
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return decode(d, out, err);
}

bool writePng(const std::string& path, const uint32_t* argb, int w, int h) {
    std::vector<uint8_t> raw;
    raw.reserve(static_cast<size_t>(h) * (static_cast<size_t>(w) * 4 + 1));
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);
        for (int x = 0; x < w; ++x) {
            uint32_t p = argb[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
            raw.push_back(static_cast<uint8_t>(p >> 16)); raw.push_back(static_cast<uint8_t>(p >> 8)); raw.push_back(static_cast<uint8_t>(p)); raw.push_back(static_cast<uint8_t>(p >> 24));
        }
    }
    // zlib stream with stored (uncompressed) blocks
    std::vector<uint8_t> z = {0x78, 0x01};
    size_t pos = 0;
    while (pos < raw.size() || raw.empty()) {
        size_t n = std::min<size_t>(65535, raw.size() - pos);
        bool last = pos + n >= raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back(static_cast<uint8_t>(n)); z.push_back(static_cast<uint8_t>(n >> 8));
        z.push_back(static_cast<uint8_t>(~n)); z.push_back(static_cast<uint8_t>((~n) >> 8));
        z.insert(z.end(), raw.begin() + static_cast<long>(pos), raw.begin() + static_cast<long>(pos + n));
        pos += n;
        if (last) break;
    }
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    put32(z, (b << 16) | a);
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::vector<uint8_t> ihdr;
    put32(ihdr, static_cast<uint32_t>(w)); put32(ihdr, static_cast<uint32_t>(h));
    ihdr.push_back(8); ihdr.push_back(6); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    chunk(out, "IHDR", ihdr);
    chunk(out, "IDAT", z);
    chunk(out, "IEND", {});
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
    return f.good();
}

}  // namespace cxi_image
