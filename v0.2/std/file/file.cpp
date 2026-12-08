#include "runtime/cxi_internal.h"
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>

extern "C" {

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

CxiStr* cxi_file_read(CxiStr* path) {
    std::ifstream in(cxi_path_of(path), std::ios::binary);
    if (!in) {
        cxi_raise_cstr("cannot open file for reading");
        return cxi_str_new("", 0);
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string data = ss.str();
    return cxi_str_new(data.data(), static_cast<int64_t>(data.size()));
}

void cxi_file_write(CxiStr* path, CxiStr* data) {
    std::ofstream out(cxi_path_of(path), std::ios::binary | std::ios::trunc);
    if (!out) {
        cxi_raise_cstr("cannot open file for writing");
        return;
    }
    if (data && data->len > 0) out.write(cxi_sdata(data), data->len);
}

void cxi_file_append(CxiStr* path, CxiStr* data) {
    std::ofstream out(cxi_path_of(path), std::ios::binary | std::ios::app);
    if (!out) {
        cxi_raise_cstr("cannot open file for appending");
        return;
    }
    if (data && data->len > 0) out.write(cxi_sdata(data), data->len);
}

int32_t cxi_file_exists(CxiStr* path) {
    struct stat st;
    return stat(cxi_path_of(path).c_str(), &st) == 0 ? 1 : 0;
}

void cxi_file_remove(CxiStr* path) {
    if (::remove(cxi_path_of(path).c_str()) != 0) cxi_raise_cstr("cannot remove file");
}

void cxi_file_rename(CxiStr* from, CxiStr* to) {
    if (::rename(cxi_path_of(from).c_str(), cxi_path_of(to).c_str()) != 0)
        cxi_raise_cstr("cannot rename file");
}

int64_t cxi_file_size(CxiStr* path) {
    struct stat st;
    if (stat(cxi_path_of(path).c_str(), &st) != 0) return -1;
    return static_cast<int64_t>(st.st_size);
}

void cxi_file_mkdir(CxiStr* path) {
    if (::mkdir(cxi_path_of(path).c_str(), 0777) != 0) cxi_raise_cstr("cannot create directory");
}

CxiStr* cxi_file_list(CxiStr* path) {
    std::string p = cxi_path_of(path);
    DIR* dir = opendir(p.c_str());
    if (!dir) {
        cxi_raise_cstr("cannot open directory");
        return cxi_str_new("", 0);
    }
    std::string out;
    struct dirent* ent;
    while ((ent = readdir(dir)) != nullptr) {
        std::string name = ent->d_name;
        if (name == "." || name == "..") continue;
        if (!out.empty()) out.push_back('\n');
        out += name;
    }
    closedir(dir);
    return cxi_str_new(out.data(), static_cast<int64_t>(out.size()));
}

CxiStr* cxi_file_read_lines(CxiStr* path) {
    CxiStr* text = cxi_file_read(path);
    CxiList* list = static_cast<CxiList*>(cxi_list_new(8));
    int64_t start = 0;
    for (int64_t i = 0; i <= text->len; ++i) {
        if (i == text->len || cxi_sdata(text)[i] == '\n') {
            int64_t end = i;
            if (end > start && cxi_sdata(text)[end - 1] == '\r') --end;
            // Do not emit a trailing empty line for a file ending with '\n'.
            if (!(i == text->len && start == text->len)) {
                CxiStr* line = cxi_str_new(cxi_sdata(text) + start, end - start);
                cxi_list_push(list, &line);
            }
            start = i + 1;
        }
    }
    return reinterpret_cast<CxiStr*>(list);
}

} // extern "C"
