// SPDX-License-Identifier: GPL-3.0-or-later
// Modified for the macOS Chinese fork by Fxk2020, 2026-12-19. See THIRD_PARTY.md.
// The player's game files (lane P106): the checks the app's first-run setup makes on a game folder
// (its MIX files, a supported game.exe or gamemd.exe) and the iOS one-time import, shared by the
// engines' app mode (app_mode.hpp) and the combined app's launcher (launcher.cpp, in the thin host,
// which has no game code). Header only and inline: the thin host and each engine have their own copy.
// No SDL here. The Windows thin host (no POSIX layer) has only the folder checks; the engines
// (RA2_NATIVE_GAME) have the import too, through the port's POSIX layer on Windows, as before.
#pragma once
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <ctype.h>
#include <unistd.h>
#include <map>
#include <string>
#include <vector>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#if !TARGET_OS_IPHONE
#include <crt_externs.h>
#include <spawn.h>
#include <sys/wait.h>
#endif
#endif

#include "ra2port/game_builds.hpp"

namespace gamefiles {

inline bool is_dir(std::string const &path)
{
    struct stat st;
    return !path.empty() && stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
inline bool is_file(std::string const &path)
{
    struct stat st;
    return !path.empty() && stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

// A file in dir by name, any case (installations differ: RA2.MIX, ra2.mix).
inline std::string find_file(std::string const &dir, const char *name)
{
    DIR *d = opendir(dir.c_str());
    if (!d) return "";
    std::string found;
    while (struct dirent *e = readdir(d)) {
        if (!strcasecmp(e->d_name, name)) { found = dir + "/" + e->d_name; break; }
    }
    closedir(d);
    return found;
}

// The MIX files a base Red Alert 2 installation has: the missing ones, or "". Yuri's Revenge
// (lane Y7) reads both games' MIX files: its own four as well.
inline std::string missing_mix(std::string const &dir, ra2build::Game game)
{
    static const char *const required[] = {"ra2.mix", "language.mix", "multi.mix", "theme.mix",
                                           "ra2md.mix", "langmd.mix", "multimd.mix", "thememd.mix"};
    std::string missing;
    for (const char *name : required) {
        if (game != ra2build::Game::yr && !strncmp(name + strlen(name) - 6, "md.mix", 6)) continue;
        if (!is_file(find_file(dir, name))) missing += (missing.empty() ? "" : ", ") + std::string(name);
    }
    return missing;
}

enum class Exe { missing, supported, other };
// Why the last checked game.exe was refused (ra2build::classify).
inline std::string &exe_reason() { static std::string r; return r; }
inline Exe check_exe(std::string const &path, std::string &digest, long long &size, ra2build::Game game)
{
    digest.clear();
    size = 0;
    FILE *f = path.empty() ? nullptr : fopen(path.c_str(), "rb");
    if (!f) return Exe::missing;
    ra2build::Sha256 whole;
    unsigned char buf[65536];
    size_t n;
    std::vector<unsigned char> file;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
        whole.update(buf, n);
        file.insert(file.end(), buf, buf + n);
        size += (long long)n;
    }
    fclose(f);
    char hex[65];
    whole.hex(hex);
    digest = hex;
    // The target, or another build with the target's data (ra2port/game_builds.hpp).
    ra2build::Kind kind = ra2build::classify(file.data(), file.size(), digest, [](unsigned char const *p, size_t len) {
        ra2build::Sha256 part;
        part.update(p, len);
        char h[65];
        part.hex(h);
        return std::string(h);
    }, &exe_reason(), game);
    return kind == ra2build::Kind::other ? Exe::other : Exe::supported;
}

// The imported files are complete for a game: "" or why not (iOS's GameData; lane Y9).
inline std::string imported_problem(std::string const &dir, ra2build::Game game)
{
    if (!is_dir(dir)) return "no game files have been imported";
    std::string missing = missing_mix(dir, game);
    if (!missing.empty()) return "missing " + missing;
    if (!is_file(dir + "/binkw32.dll")) return "missing BINKW32.DLL";
    std::string digest;
    long long size = 0;
    Exe exe = check_exe(dir + "/" + ra2build::exe_name(game), digest, size, game);
    std::string name = ra2build::exe_name(game);
    if (exe == Exe::missing) return "missing " + name;
    if (exe == Exe::other)
        return name + " is a build the native game cannot read (" + exe_reason() + "). " + ra2build::refusal_advice(game, digest);
    return "";
}

#if !defined(_WIN32) || defined(RA2_NATIVE_GAME)
// ---- iOS: the game files imported once into the app (Scout1247) ----------
// An iOS app cannot read a folder in place from one start to the next, so the
// first start copies the files the native game reads from the folder the user
// picks (Files: a Mac share, a USB drive, On My iPhone) into the app's own
// Library/Application Support/RA2Native/GameData, names lower-cased (the
// container's volume is case-sensitive; the port's lookups ignore case), then
// checks them: the four base MIX files, a supported game.exe and BINKW32.DLL.
// The copy is built beside the old one and swapped in by rename, so a failed or
// cancelled import keeps the previous files. Later starts skip the picker.
// Only these names are copied (base Red Alert 2; Yuri's Revenge files and
// everything else stay behind): never code to run, only data and the two
// Windows files the port reads data from (game.exe's tables and dialogs,
// BINKW32.DLL's Bink tables). Yuri's Revenge's app (lane Y7) takes its own
// files as well (gamemd.exe instead of game.exe, ra2md/langmd/multimd/thememd.mix,
// expandmd*, mapsmd*, movmd*, ecachemd*, elocalmd*) beside the RA2 MIX files it
// also reads. both_games (the one-game app, lane Y8): each import takes both games' files, so
// the other game finds its own in the same GameData (an import replaces the whole folder).
inline bool import_wanted(std::string const &lower, ra2build::Game game, bool both_games)
{
    auto ends = [&](const char *suffix) {
        size_t n = strlen(suffix);
        return lower.size() > n && lower.compare(lower.size() - n, n, suffix) == 0;
    };
    auto numbered = [&](const char *stem, const char *ext) {   // stem + digits + ext
        size_t a = strlen(stem), b = strlen(ext);
        if (lower.size() <= a + b || lower.compare(0, a, stem) != 0 || !ends(ext)) return false;
        for (size_t i = a; i < lower.size() - b; ++i) if (lower[i] < '0' || lower[i] > '9') return false;
        return true;
    };
    if (lower == ra2build::exe_name(game) || lower == "binkw32.dll") return true;
    if (both_games && (lower == ra2build::exe_name(ra2build::Game::ra2) || lower == ra2build::exe_name(ra2build::Game::yr)))
        return true;
    bool yr_files = both_games || game == ra2build::Game::yr;
    for (const char *name : {"ra2.mix", "language.mix", "multi.mix", "theme.mix", "wdt.mix"}) if (lower == name) return true;
    for (const char *stem : {"maps", "movies", "expand", "ecache", "elocal"}) if (numbered(stem, ".mix")) return true;
    if (yr_files) {
        for (const char *name : {"ra2md.mix", "langmd.mix", "multimd.mix", "thememd.mix"}) if (lower == name) return true;
        for (const char *stem : {"expandmd", "mapsmd", "movmd", "ecachemd", "elocalmd"}) if (numbered(stem, ".mix")) return true;
    }
    for (const char *ext : {".mmx", ".map", ".mpr", ".yrm", ".yro", ".fnt", ".ini", ".csf", ".pkt"}) if (ends(ext)) return true;
    return false;
}

inline void make_dirs(std::string const &path)
{
    for (size_t i = 1; i <= path.size(); ++i)
        if (i == path.size() || path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
}

inline bool copy_file(std::string const &from, std::string const &to)
{
    int in = open(from.c_str(), O_RDONLY);
    if (in < 0) return false;
    int out = open(to.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    bool ok = out >= 0;
    static char buf[1 << 20];
    while (ok) {
        ssize_t n = read(in, buf, sizeof buf);
        if (n == 0) break;
        if (n < 0) { if (errno == EINTR) continue; ok = false; break; }
        for (ssize_t done = 0; ok && done < n;) {
            ssize_t w = write(out, buf + done, (size_t)(n - done));
            if (w < 0 && errno == EINTR) continue;
            if (w <= 0) ok = false;
            else done += w;
        }
    }
    if (out >= 0 && close(out) != 0) ok = false;
    close(in);
    return ok;
}

// Two files with the same contents, as far as an import needs to know (lane Y9): the same size,
// and the same bytes when small (a game's MIX files are told apart by name and size).
inline bool same_file(std::string const &a, std::string const &b)
{
    struct stat sa, sb;
    if (stat(a.c_str(), &sa) != 0 || stat(b.c_str(), &sb) != 0 || !S_ISREG(sa.st_mode) || !S_ISREG(sb.st_mode)) return false;
    if (sa.st_size != sb.st_size) return false;
    if (sa.st_size > (16 << 20)) return true;
    FILE *fa = fopen(a.c_str(), "rb"), *fb = fopen(b.c_str(), "rb");
    bool same = fa && fb;
    static char ba[1 << 16], bb[1 << 16];
    while (same) {
        size_t na = fread(ba, 1, sizeof ba, fa), nb = fread(bb, 1, sizeof bb, fb);
        if (na != nb || memcmp(ba, bb, na) != 0) same = false;
        if (na == 0) break;
    }
    if (fa) fclose(fa);
    if (fb) fclose(fb);
    return same;
}

inline void remove_tree(std::string const &path)
{
    if (DIR *d = opendir(path.c_str())) {
        while (struct dirent *e = readdir(d)) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            std::string child = path + "/" + e->d_name;
            if (is_dir(child)) remove_tree(child);
            else unlink(child.c_str());
        }
        closedir(d);
    }
    rmdir(path.c_str());
}

// A start after an import that stopped between its two renames finds the
// previous files under GameData.previous: they are put back.
inline void recover_import(std::string const &dir)
{
    std::string previous = dir + ".previous";
    if (!is_dir(dir) && is_dir(previous)) rename(previous.c_str(), dir.c_str());
}

// Copies the wanted files of source into dir (support/GameData); "" or the reason it failed
// (the previous files are kept then). game: the game whose files must be complete afterwards.
// both_games (the one-game app, lane Y9): a file imported before that is the same as the folder's
// is linked, not copied again, and the files imported before that the folder does not have are
// kept (the Red Alert 2 import, then a folder with Yuri's Revenge's files). exclude_from_backup:
// the platform's call for the finished folder (the user can import the files again).
inline std::string import_game_files(std::string source, std::string const &support, std::string const &dir,
                                     ra2build::Game game, bool both_games, void (*exclude_from_backup)(const char *))
{
    while (source.size() > 1 && source.back() == '/') source.pop_back();
    std::string staging = dir + ".importing", previous = dir + ".previous";
    char real_source[PATH_MAX], real_support[PATH_MAX];
    make_dirs(support);
    if (realpath(source.c_str(), real_source) && realpath(support.c_str(), real_support) &&
        !strncmp(real_source, real_support, strlen(real_support)))
        return "choose a folder outside the app's own files";
    remove_tree(staging);
    make_dirs(staging);
    DIR *d = opendir(source.c_str());
    if (!d) return "the folder cannot be read (" + std::string(strerror(errno)) + ")";
    std::map<std::string, std::string> by_lower;
    std::string problem;
    while (struct dirent *e = readdir(d)) {
        std::string lower = e->d_name;
        for (char &c : lower) c = (char)tolower((unsigned char)c);
        if (lower.compare(0, 2, "._") == 0 || !import_wanted(lower, game, both_games)) continue;
        std::string from = source + "/" + e->d_name;
        struct stat st;
        if (lstat(from.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;     // ordinary files only
        if (!by_lower.emplace(lower, e->d_name).second) { problem = "two files are named " + lower + " apart from case"; break; }
    }
    closedir(d);
    long long bytes = 0;
    int files = 0;
    int linked = 0;
    for (auto const &kv : by_lower) {
        if (!problem.empty()) break;
        if (both_games && same_file(source + "/" + kv.second, dir + "/" + kv.first) &&
            link((dir + "/" + kv.first).c_str(), (staging + "/" + kv.first).c_str()) == 0) {
            ++linked;
            ++files;
            continue;
        }
        if (!copy_file(source + "/" + kv.second, staging + "/" + kv.first)) problem = "copying " + kv.second + " failed (" + strerror(errno) + ")";
        struct stat st;
        if (stat((staging + "/" + kv.first).c_str(), &st) == 0) bytes += st.st_size;
        ++files;
    }
    // An import adds to the files imported before, keeping each file the chosen folder does not
    // have; a file it has replaces the old one. Hard links in the same volume (a copy where linking
    // fails), so nothing is copied twice.
    int kept = 0;
    if (both_games && problem.empty() && is_dir(dir)) {
        if (DIR *old = opendir(dir.c_str())) {
            while (struct dirent *e = readdir(old)) {
                std::string name = e->d_name;
                if (name == "." || name == ".." || by_lower.count(name)) continue;
                std::string from = dir + "/" + name, to = staging + "/" + name;
                struct stat st;
                if (lstat(from.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
                if (link(from.c_str(), to.c_str()) != 0 && !copy_file(from, to)) {
                    problem = "keeping the imported " + name + " failed (" + strerror(errno) + ")";
                    break;
                }
                ++kept;
            }
            closedir(old);
        }
    }
    if (kept || linked) fprintf(stderr, "app: import keeps %d file(s) imported before and %d the same as the folder's\n", kept, linked);
    if (problem.empty()) problem = imported_problem(staging, game);
    if (!problem.empty()) {
        remove_tree(staging);
        fprintf(stderr, "app: import from %s failed: %s\n", source.c_str(), problem.c_str());
        return problem;
    }
    remove_tree(previous);
    if (is_dir(dir) && rename(dir.c_str(), previous.c_str()) != 0) { remove_tree(staging); return "the old files could not be moved aside"; }
    if (rename(staging.c_str(), dir.c_str()) != 0) {
        rename(previous.c_str(), dir.c_str());
        remove_tree(staging);
        return "the new files could not be put in place";
    }
    remove_tree(previous);
    if (exclude_from_backup) exclude_from_backup(dir.c_str());
    fprintf(stderr, "app: imported %d files (%lld bytes) from %s into %s\n", files, bytes, source.c_str(), dir.c_str());
    return "";
}

// Smart folder resolver: accepts a folder, a file inside a game folder (e.g. game.exe or ra2.mix),
// or a parent wrapper folder (up to max_depth subdirectories deep). Prefers a folder containing both
// Red Alert 2 and Yuri's Revenge over Red Alert 2 alone.
inline std::string find_game_dir(std::string const &input, int max_depth = 2)
{
    if (input.empty()) return "";
    std::string root = input;
    while (root.size() > 1 && (root.back() == '/' || root.back() == '\\')) root.pop_back();
    if (is_file(root)) {
        size_t slash = root.find_last_of("/\\");
        if (slash == std::string::npos) return "";
        root = slash == 0 ? "/" : root.substr(0, slash);
    }
    if (!is_dir(root)) return "";
    if (missing_mix(root, ra2build::Game::yr).empty()) return root;
    std::string ra2_only = missing_mix(root, ra2build::Game::ra2).empty() ? root : "";

    std::vector<std::pair<std::string, int>> queue = {{root, 0}};
    for (size_t qi = 0; qi < queue.size(); ++qi) {
        std::string cur = queue[qi].first;
        int depth = queue[qi].second;
        if (depth >= max_depth) continue;
        DIR *d = opendir(cur.c_str());
        if (!d) continue;
        std::vector<std::string> subs;
        while (struct dirent *e = readdir(d)) {
            if (e->d_name[0] == '.') continue;
            if (!strcmp(e->d_name, "__MACOSX") || !strcmp(e->d_name, "node_modules")) continue;
            std::string name = e->d_name;
            if (name.size() > 4 && !strcasecmp(name.c_str() + name.size() - 4, ".app")) continue;
            std::string child = (cur == "/" ? "" : cur) + "/" + name;
            struct stat st;
            if (lstat(child.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
            subs.push_back(child);
        }
        closedir(d);
        for (std::string const &sub : subs) {
            if (missing_mix(sub, ra2build::Game::yr).empty()) return sub;
            if (ra2_only.empty() && missing_mix(sub, ra2build::Game::ra2).empty()) ra2_only = sub;
            if (depth + 1 < max_depth) queue.push_back({sub, depth + 1});
        }
    }
    return ra2_only;
}

inline bool ends_with_ci(std::string const &s, const char *suffix)
{
    size_t n = strlen(suffix);
    return s.size() >= n && !strcasecmp(s.c_str() + s.size() - n, suffix);
}

// Copy any Windows SAVE*.SAV files from source_dir into support/Game/YR (if YR present) or support/Game
// without overwriting existing macOS saves. Returns count of newly copied save files.
inline int copy_windows_saves(std::string const &source_dir, std::string const &support_dir)
{
    if (!is_dir(source_dir) || support_dir.empty()) return 0;
    bool has_yr = missing_mix(source_dir, ra2build::Game::yr).empty();
    std::string dst_dir = support_dir + (has_yr ? "/Game/YR" : "/Game");
    DIR *d = opendir(source_dir.c_str());
    if (!d) return 0;
    int copied = 0;
    while (struct dirent *e = readdir(d)) {
        if (e->d_name[0] == '.') continue;
        std::string name = e->d_name;
        if (!ends_with_ci(name, ".sav")) continue;
        std::string from = source_dir + "/" + name;
        struct stat st;
        if (lstat(from.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
        make_dirs(dst_dir);
        std::string to = dst_dir + "/" + name;
        if (is_file(to)) continue;
        if (copy_file(from, to)) ++copied;
    }
    closedir(d);
    if (copied > 0) fprintf(stderr, "app: migrated %d Windows save(s) into %s\n", copied, dst_dir.c_str());
    return copied;
}

#if defined(__APPLE__) && !TARGET_OS_IPHONE
inline bool is_external_volume(std::string const &path)
{
    static const char *kVol = "/Volumes/";
    if (path.compare(0, 9, kVol) != 0) return false;
    size_t next = path.find('/', 9);
    std::string mount = next == std::string::npos ? path : path.substr(0, next);
    struct stat st_root, st_mnt;
    if (stat("/", &st_root) == 0 && stat(mount.c_str(), &st_mnt) == 0 && st_root.st_dev == st_mnt.st_dev)
        return false;
    return true;
}

inline std::string auto_scan_mac_game_dirs(std::string const &support_dir)
{
    std::vector<std::string> roots;
    if (!support_dir.empty()) roots.push_back(support_dir + "/GameData");
    if (const char *home = getenv("HOME")) {
        std::string h(home);
        roots.push_back(h + "/Downloads");
        roots.push_back(h + "/Desktop");
        roots.push_back(h + "/Documents");
        roots.push_back(h + "/Games");
    }
    roots.push_back("/Applications");

    // Also scan mounted USB drives / external SSDs under /Volumes/
    if (DIR *vd = opendir("/Volumes")) {
        struct stat st_root;
        bool have_root = (stat("/", &st_root) == 0);
        while (struct dirent *e = readdir(vd)) {
            if (e->d_name[0] == '.') continue;
            std::string mnt = std::string("/Volumes/") + e->d_name;
            struct stat st;
            if (stat(mnt.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
            if (have_root && st.st_dev == st_root.st_dev) continue;
            roots.push_back(mnt);
        }
        closedir(vd);
    }

    std::string ra2_fallback;
    for (std::string const &r : roots) {
        std::string found = find_game_dir(r, 2);
        if (found.empty()) continue;
        if (missing_mix(found, ra2build::Game::yr).empty()) return found;
        if (ra2_fallback.empty()) ra2_fallback = found;
    }
    return ra2_fallback;
}

inline std::string extract_zip_and_import_mac(std::string const &zip_path, std::string const &support_dir,
                                              std::string const &dest_dir, int *saves_copied = nullptr)
{
    if (saves_copied) *saves_copied = 0;
    if (!is_file(zip_path)) return "未找到指定的压缩包文件";
    make_dirs(support_dir);
    const char *td = getenv("TMPDIR");
    std::string tmpl = (td && *td ? std::string(td) : std::string("/tmp"));
    while (tmpl.size() > 1 && tmpl.back() == '/') tmpl.pop_back();
    tmpl += "/ra2-zip-XXXXXX";
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    if (!mkdtemp(buf.data())) return "创建临时解压目录失败";
    std::string tmp(buf.data());

    // Unpack with macOS built-in /usr/bin/ditto -x -k (no shell, preserves UTF-8 & Windows zips cleanly).
    char *argv[] = {(char *)"/usr/bin/ditto", (char *)"-x", (char *)"-k",
                    (char *)zip_path.c_str(), (char *)tmp.c_str(), nullptr};
    pid_t pid = 0;
    int sp = posix_spawn(&pid, "/usr/bin/ditto", nullptr, nullptr, argv, *_NSGetEnviron());
    if (sp != 0) {
        remove_tree(tmp);
        return "启动系统解压工具失败";
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        remove_tree(tmp);
        return "解压 ZIP 失败，请确认压缩包完整未损坏";
    }

    std::string found = find_game_dir(tmp, 3);
    if (found.empty()) {
        remove_tree(tmp);
        return "压缩包内未找到有效的红警 2 目录（缺少 ra2.mix）";
    }
    std::string err = import_game_files(found, support_dir, dest_dir, ra2build::Game::ra2, true, nullptr);
    if (err.empty()) {
        int n = copy_windows_saves(found, support_dir);
        if (saves_copied) *saves_copied = n;
    }
    remove_tree(tmp);
    return err;
}
#endif
#endif

}  // namespace gamefiles
