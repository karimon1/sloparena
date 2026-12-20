#include "core/fs.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "core/log.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace da {
namespace {
std::string g_root = ".";
std::string g_exeDir = ".";

// Environment variable holding a path.
std::optional<fs::path> envPath(const char* name) {
#ifdef _WIN32
    const wchar_t* v = _wgetenv(std::wstring(name, name + std::char_traits<char>::length(name)).c_str());
#else
    const char* v = std::getenv(name);
#endif
    if (!v || !*v) return std::nullopt;
    return fs::path(v);
}

bool looksLikeRoot(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p / "shaders", ec) && fs::exists(p / "maps", ec);
}
}  // namespace

fs::path fsPath(const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }

std::string fsString(const fs::path& p) {
    std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

FILE* fsOpen(const std::string& path, const char* mode) {
#ifdef _WIN32
    return _wfopen(fsPath(path).c_str(), std::wstring(mode, mode + std::char_traits<char>::length(mode)).c_str());
#else
    return std::fopen(path.c_str(), mode);
#endif
}

void fsInit(const char* argv0) {
    std::error_code ec;
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    fs::path exe = n ? fs::path(std::wstring(buf, n)) : fs::path();
    if (n == 0) ec = std::make_error_code(std::errc::no_such_file_or_directory);
#else
    fs::path exe = fs::read_symlink("/proc/self/exe", ec);
#endif
    if (ec && argv0) exe = fs::absolute(argv0, ec);
    g_exeDir = fsString(exe.parent_path());

    std::vector<fs::path> candidates;
    if (auto env = envPath("SLOPARENA_DATA")) candidates.push_back(*env);
    candidates.push_back(exe.parent_path());
    candidates.push_back(exe.parent_path().parent_path());
    candidates.push_back(exe.parent_path() / ".." / "share" / "sloparena");
    candidates.push_back(fs::current_path(ec));
    for (auto& c : candidates) {
        if (looksLikeRoot(c)) {
            g_root = fsString(fs::weakly_canonical(c, ec));
            LOGI("data root: %s", g_root.c_str());
            return;
        }
    }
    LOGW("could not locate data root; using cwd");
    g_root = ".";
}

const std::string& fsDataRoot() { return g_root; }
std::string fsDataPath(const std::string& rel) { return g_root + "/" + rel; }
std::string fsExeDir() { return g_exeDir; }

std::string fsUserDir() {
    fs::path base = ".";
#ifdef _WIN32
    if (auto a = envPath("APPDATA")) base = *a;
#else
    if (auto x = envPath("XDG_CONFIG_HOME")) base = *x;
    else if (auto h = envPath("HOME")) base = *h / ".config";
#endif
    std::error_code ec;
    fs::create_directories(base / "sloparena", ec);
    return fsString(base) + "/sloparena";
}

std::optional<std::string> fsReadText(const std::string& path) {
    std::ifstream f(fsPath(path), std::ios::binary);
    if (!f) return std::nullopt;
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::optional<std::vector<uint8_t>> fsReadBinary(const std::string& path) {
    std::ifstream f(fsPath(path), std::ios::binary);
    if (!f) return std::nullopt;
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

bool fsWriteText(const std::string& path, const std::string& text) {
    std::ofstream f(fsPath(path), std::ios::binary);
    if (!f) return false;
    f << text;
    return (bool)f;
}

int64_t fsModTime(const std::string& path) {
    std::error_code ec;
    auto t = fs::last_write_time(fsPath(path), ec);
    if (ec) return 0;
    return (int64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch()).count();
}

bool fsExists(const std::string& path) {
    std::error_code ec;
    return fs::exists(fsPath(path), ec);
}

std::vector<std::string> fsListDir(const std::string& dir, const std::string& ext) {
    std::vector<std::string> out;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(fsPath(dir), ec)) {
        if (e.is_regular_file() && e.path().extension() == ext) out.push_back(fsString(e.path().filename()));
    }
    std::sort(out.begin(), out.end());
    return out;
}
}  // namespace da
