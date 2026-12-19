// SPDX-License-Identifier: GPL-3.0-or-later
// Modified for the macOS Chinese fork by Fxk2020, 2026-12-19. See THIRD_PARTY.md.
// The combined app's launcher (lane P106, issue #9; launcher.hpp). One file for the Mac, Windows and iOS, drawn with
// SDL's renderer. Round 2 (the user's choice of the "themed" mockup): the game's own shell backdrop fills the window
// (launcher_art.cpp: MNSCRNL.SHP with SHELL.PAL, read from the player's ra2.mix at run time; without a folder, or
// when it cannot be read, a dark radial gradient with a faint grid and range rings); a command panel on the right
// (steel edge, a red accent): RA2 / SELECT OPERATION, two clipped-corner game buttons (status under the name, red
// glow on the selected one, greyed when unavailable), the game folder (Change..., Check Again; iOS: Import Game
// Files...), "Start directly next time", Settings Folder and Quit. Text: TrueType at the window's pixel density
// (launcher_text.cpp). The game folder is checked with the first-run setup's own checks (game_files.hpp). Mouse,
// touch (SDL's mouse events from touches) and keys (Tab and the arrows move, Return or Space press, Escape quits on
// the Mac and Windows).
//
// Tests (yr/tests/launcher.py): RA2_NATIVE_LAUNCHER_INPUT="<action>;<action>;..." runs actions a few frames apart
// through the same event path ('|' starts the next showing's actions): click:<button> (a click at the button's
// centre: ra2, yr, change, recheck, import, always, settings, quit), tap:<button> (a finger's tap there, the touch
// screen's path), key:<return|escape|tab>, folder:<path> (answers
// the next folder dialog; empty cancels), wait, quit. RA2_NATIVE_LAUNCHER_DUMP=<prefix> writes the screen (its real
// pixels) to <prefix>-<n>.bmp before each action and when the launcher ends. RA2_NATIVE_LAUNCHER_BACKDROP=0 leaves
// the game's backdrop out (the fallback is drawn).
#include "launcher.hpp"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "engine_api.h"
#include "game_files.hpp"
#include "launcher_art.hpp"
#include "launcher_text.hpp"
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#if defined(__APPLE__) && TARGET_OS_IPHONE
#define LAUNCHER_IMPORTS 1      // iOS: the game files are imported into the app (no folder kept)
#include "host_os.hpp"
#else
#define LAUNCHER_IMPORTS 0
#endif

namespace launcher {
namespace {

using launcher_text::Font;

const char *game_name(int game) { return game == RA2_ENGINE_YR ? "Yuri's Revenge" : "Red Alert 2"; }
const char *game_label(int game) { return game == RA2_ENGINE_YR ? "尤里的复仇" : "红色警戒 2"; }
const char *game_sub_en(int game) { return game == RA2_ENGINE_YR ? "YURI'S REVENGE" : "RED ALERT 2"; }
ra2build::Game build_game(int game) { return game == RA2_ENGINE_YR ? ra2build::Game::yr : ra2build::Game::ra2; }

#if LAUNCHER_IMPORTS
std::string game_data_dir() { return hostos::settings_dir() + "/GameData"; }
#endif

// The mockup's colours (option B, "Themed").
SDL_FColor rgb(uint32_t hex, float a = 1)
{
    return {((hex >> 16) & 255) / 255.0f, ((hex >> 8) & 255) / 255.0f, (hex & 255) / 255.0f, a};
}
const SDL_FColor kInk = rgb(0x090b0f), kSteel = rgb(0x232933), kSteelHi = rgb(0x343d4b), kEdge = rgb(0x5b6776),
                 kFg = rgb(0xf4f4f0), kDim = rgb(0xa7afb8), kRed = rgb(0xe03a2e), kYr = rgb(0xd43568),
                 kGold = rgb(0xe8b959), kOk = rgb(0x6ee08a), kWarn = rgb(0xf2c14e), kBad = rgb(0xff7a6b);

constexpr float kPi = 3.14159265f;

enum Tone { good, warn, bad, dim };

struct GameStatus {
    bool available = false;
    Tone tone = dim;
    std::string text;
    std::string diagnostic;  // Stable messages for log consumers, independent of the label.
};

struct Button {
    std::string id;
    SDL_FRect rect;
    bool enabled;
};

struct Pick {
    SDL_AtomicInt done;
    std::string path;
    std::string error;      // iOS: the import's
};

void SDLCALL folder_picked(void *user, const char *const *files, int)
{
    Pick *p = (Pick *)user;
    if (files && files[0]) p->path = files[0];
    else if (!files) fprintf(stderr, "launcher: folder dialog: %s\n", SDL_GetError());
    SDL_SetAtomicInt(&p->done, 1);
}

#if LAUNCHER_IMPORTS
// The picker's folder is readable only during this call: the copy runs here (as the setup's).
void import_picked(void *user, const char *path)
{
    Pick *p = (Pick *)user;
    if (path && *path) {
        p->path = path;
        p->error = gamefiles::import_game_files(path, hostos::settings_dir(), game_data_dir(), ra2build::Game::ra2, true,
                                                hostos::exclude_from_backup);
    }
    SDL_SetAtomicInt(&p->done, 1);
}
#endif

std::string upper(std::string s)
{
    for (char &c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    return s;
}

class Screen {
public:
    Screen(int preferred, std::string const &data_dir, Settings const &settings, std::string const &settings_path)
        : preferred_(preferred), data_dir_(data_dir), settings_(settings), settings_path_(settings_path)
    {
        always_ = settings_.get("launcher") == "0";
        SDL_SetAtomicInt(&pick_.done, 0);
        static int shows = 0;     // each showing takes its own part of the script ('|' between them)
        int show = shows++;
        if (const char *s = getenv("RA2_NATIVE_LAUNCHER_INPUT")) {
            std::string all = s;
            for (int i = 0; i < show; ++i) {
                size_t bar = all.find('|');
                all = bar == std::string::npos ? std::string() : all.substr(bar + 1);
            }
            all = all.substr(0, all.find('|'));
            for (size_t at = 0; at <= all.size();) {
                size_t semi = all.find(';', at);
                if (semi == std::string::npos) semi = all.size();
                if (semi > at) script_.push_back(all.substr(at, semi - at));
                at = semi + 1;
            }
        }
        if (const char *d = getenv("RA2_NATIVE_LAUNCHER_DUMP")) dump_prefix_ = d;
        init_mac_defaults();
    }

    struct EnhOption {
        const char *key;
        const char *label;
        std::vector<std::string> values;
        std::vector<std::string> names;
    };

    static std::vector<EnhOption> const &enh_options()
    {
        static const std::vector<EnhOption> opts = {
            {"resolution", "游戏分辨率", {"1280x800", "1680x1050", "1920x1200", "2560x1600"},
             {"1280×800 高清", "1680×1050 锐利", "1920×1200 超清", "2560×1600 Retina"}},
            {"enh_scaling", "画质超分引擎", {"superhd", "ultra", "sharp", "smooth", "nearest"},
             {"Metal FSR 超清", "Metal 极致锐化", "锐利像素", "柔和抗锯齿", "邻近像素"}},
            {"enh_hdvehicles", "3D 载具超清渲染", {"off", "2", "3"}, {"关闭", "2x 高清", "3x 超清"}},
            {"enh_uisize", "侧边栏界面缩放", {"1", "1.25", "1.5", "2"}, {"1x", "1.25x", "1.5x (推荐)", "2x"}},
            {"enh_menufill", "菜单大屏填充", {"fit", "backdrop", "off"}, {"满屏+光晕", "居中模糊背景", "原始黑边"}},
            {"enh_zoomgestures", "触控板捏合缩放", {"on", "off"}, {"开启 (0.5x~3x)", "关闭"}},
            {"enh_controls", "操作模式", {"modern", "classic"}, {"现代 (左选右攻)", "经典原版"}},
            {"enh_queuefive", "Shift 批量造5个", {"on", "off"}, {"开启", "关闭"}},
            {"enh_vsync", "垂直同步 VSync", {"on", "off"}, {"开启", "关闭"}},
            {"fullscreen", "启动窗口模式", {"0", "1"}, {"高分窗口", "无边框全屏"}},
        };
        return opts;
    }

    void write_one_ini_resolution(std::string const &ini_path, std::string const &fallback_path, int w, int h) const
    {
        size_t slash = ini_path.find_last_of("/\\");
        if (slash != std::string::npos) gamefiles::make_dirs(ini_path.substr(0, slash));
        std::vector<std::string> lines;
        FILE *f = fopen(ini_path.c_str(), "r");
        if (!f && !fallback_path.empty()) f = fopen(fallback_path.c_str(), "r");
        if (f) {
            char chunk[1024];
            std::string line;
            while (fgets(chunk, sizeof chunk, f)) {
                line += chunk;
                if (!line.empty() && line.back() == '\n') {
                    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
                    lines.push_back(line);
                    line.clear();
                }
            }
            if (!line.empty()) {
                while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
                lines.push_back(line);
            }
            fclose(f);
        }
        std::string sw = "ScreenWidth=" + std::to_string(w);
        std::string sh = "ScreenHeight=" + std::to_string(h);
        std::string hi = "AllowHiResModes=yes";
        bool in_video = false, have_video = false, wrote_w = false, wrote_h = false, wrote_hi = false;
        std::vector<std::string> out;
        auto flush_video = [&]() {
            if (!wrote_w) out.push_back(sw);
            if (!wrote_h) out.push_back(sh);
            if (!wrote_hi) out.push_back(hi);
            wrote_w = wrote_h = wrote_hi = true;
        };
        for (std::string const &l : lines) {
            if (!l.empty() && l[0] == '[') {
                if (in_video) flush_video();
                in_video = !strcasecmp(l.c_str(), "[Video]");
                have_video = have_video || in_video;
            } else if (in_video && !strncasecmp(l.c_str(), "ScreenWidth=", 12)) {
                out.push_back(sw); wrote_w = true; continue;
            } else if (in_video && !strncasecmp(l.c_str(), "ScreenHeight=", 13)) {
                out.push_back(sh); wrote_h = true; continue;
            } else if (in_video && !strncasecmp(l.c_str(), "AllowHiResModes=", 16)) {
                out.push_back(hi); wrote_hi = true; continue;
            }
            out.push_back(l);
        }
        if (in_video) flush_video();
        if (!have_video) { out.push_back("[Video]"); flush_video(); }
        std::string tmp = ini_path + ".tmp";
        if (FILE *o = fopen(tmp.c_str(), "w")) {
            for (std::string const &l : out) fprintf(o, "%s\r\n", l.c_str());
            fclose(o);
            rename(tmp.c_str(), ini_path.c_str());
        }
    }

    void apply_resolution_setting(std::string const &res)
    {
        int w = 0, h = 0;
        if (sscanf(res.c_str(), "%dx%d", &w, &h) != 2 || w < 800 || h < 600) return;
        std::string base = settings_path_;
        size_t slash = base.find_last_of("/\\");
        if (slash != std::string::npos) base.resize(slash);
        if (base.empty()) return;
        std::string ra2_fb = data_dir_.empty() ? "" : gamefiles::find_file(data_dir_, "RA2.INI");
        std::string yr_fb = data_dir_.empty() ? "" : gamefiles::find_file(data_dir_, "RA2MD.INI");
        write_one_ini_resolution(base + "/Game/RA2.INI", ra2_fb, w, h);
        write_one_ini_resolution(base + "/Game/YR/RA2MD.INI", yr_fb, w, h);
        fprintf(stderr, "launcher: resolution set to %dx%d\n", w, h);
    }

    void init_mac_defaults()
    {
#if defined(__APPLE__) && !LAUNCHER_IMPORTS
        // Apply Mac-optimized HD preset defaults once on interactive first launch
        // (left untouched when running scripted tests so test expectations stay intact).
        if (!script_.empty()) return;
        if (settings_.get("mac_preset_init") == "3") return;
        apply_mac_preset(true);
        settings_.set("mac_preset_init", "3");
#endif
    }

    void apply_mac_preset(bool enhanced)
    {
        if (enhanced) {
            settings_.set("resolution", "1920x1200");
            apply_resolution_setting("1920x1200");
            settings_.set("enh_controls", "modern");
            settings_.set("enh_zoomgestures", "on");
            settings_.set("enh_hdvehicles", "3");
            settings_.set("enh_scaling", "superhd");
            settings_.set("enh_menufill", "fit");
            settings_.set("enh_uisize", "1.5");
            settings_.set("enh_queuefive", "on");
            settings_.set("enh_vsync", "on");
        } else {
            settings_.set("resolution", "1280x800");
            apply_resolution_setting("1280x800");
            settings_.set("enh_controls", "classic");
            settings_.set("enh_zoomgestures", "off");
            settings_.set("enh_hdvehicles", "off");
            settings_.set("enh_scaling", "sharp");
            settings_.set("enh_menufill", "off");
            settings_.set("enh_uisize", "1");
            settings_.set("enh_queuefive", "off");
            settings_.set("enh_vsync", "off");
        }
    }

    std::string enh_current_value(EnhOption const &opt) const
    {
        std::string v = settings_.get(opt.key);
        for (auto const &cand : opt.values)
            if (cand == v) return v;
        if (!strcmp(opt.key, "resolution")) return "1920x1200";
        if (!strcmp(opt.key, "enh_controls")) return "classic";
        if (!strcmp(opt.key, "enh_zoomgestures")) return "off";
        if (!strcmp(opt.key, "enh_hdvehicles")) return "off";
        if (!strcmp(opt.key, "enh_scaling")) return "sharp";
        if (!strcmp(opt.key, "enh_menufill")) return "off";
        if (!strcmp(opt.key, "enh_uisize")) return "1";
        if (!strcmp(opt.key, "enh_queuefive")) return "off";
        if (!strcmp(opt.key, "enh_vsync")) return "off";
        return opt.values[0];
    }

    std::string enh_current_name(EnhOption const &opt) const
    {
        std::string v = enh_current_value(opt);
        for (size_t i = 0; i < opt.values.size(); ++i)
            if (opt.values[i] == v) return opt.names[i];
        return opt.names[0];
    }

    void cycle_enh_option(size_t idx)
    {
        auto const &opts = enh_options();
        if (idx >= opts.size()) return;
        EnhOption const &opt = opts[idx];
        std::string cur = enh_current_value(opt);
        size_t pos = 0;
        for (size_t i = 0; i < opt.values.size(); ++i)
            if (opt.values[i] == cur) pos = i;
        std::string next = opt.values[(pos + 1) % opt.values.size()];
        settings_.set(opt.key, next.c_str());
        if (!strcmp(opt.key, "resolution")) apply_resolution_setting(next);
    }

    Choice run(SDL_Window *existing)
    {
        Choice choice;
        window_ = existing;
        if (!make_window()) {
            choice.game = preferred_;
            return choice;
        }
        check();
        focus_ = status_[preferred_].available ? (preferred_ == RA2_ENGINE_YR ? "yr" : "ra2")
                 : status_[1 - preferred_].available ? (preferred_ == RA2_ENGINE_YR ? "ra2" : "yr")
                 : LAUNCHER_IMPORTS ? "import" : "change";
        fprintf(stderr, "launcher: shown (%s)\n", LAUNCHER_IMPORTS ? "imported game files" : data_dir_.empty() ? "no game folder" : data_dir_.c_str());
        int frame = 0;
        while (result_ == -2) {
            SDL_Event e;
            if (SDL_WaitEventTimeout(&e, script_.empty() ? 100 : 16)) {
                handle(e);
                while (SDL_PollEvent(&e)) handle(e);
            }
            if (picking_ && SDL_GetAtomicInt(&pick_.done)) finish_pick();
#if defined(__APPLE__) && !LAUNCHER_IMPORTS
            if (picking_zip_ && SDL_GetAtomicInt(&zip_pick_.done)) finish_zip_pick();
            if (importing_ && SDL_GetAtomicInt(&import_done_)) finish_bg_import();
#endif
            draw();
            ++frame;
            if (!script_.empty() && !picking_ && frame % 6 == 0) {
                dump();
                std::string action = script_.front();
                script_.erase(script_.begin());
                scripted(action);
            }
            SDL_RenderPresent(renderer_);
        }
        draw();
        dump();
        SDL_RenderPresent(renderer_);
#if defined(__APPLE__) && !LAUNCHER_IMPORTS
        if (import_thread_.joinable()) import_thread_.join();
#endif
        text_.reset();
        if (backdrop_) SDL_DestroyTexture(backdrop_);
        backdrop_ = nullptr;
        SDL_DestroyRenderer(renderer_);
        renderer_ = nullptr;
        choice.game = result_;
        choice.window = window_;
        choice.folder_changed = folder_changed_;
        choice.data_dir = data_dir_;
        return choice;
    }

private:
    int preferred_;
    std::string data_dir_;
    Settings settings_;
    std::string settings_path_;
    SDL_Window *window_ = nullptr;
    SDL_Renderer *renderer_ = nullptr;
    GameStatus status_[2];
    std::string folder_note_;
    Tone folder_tone_ = dim;
    bool always_ = false;
    bool enh_open_ = false;
    bool guide_open_ = false;
    bool dragging_file_ = false;
    bool folder_changed_ = false;
    std::string focus_, hover_, pressed_;
    std::vector<Button> buttons_;
    std::vector<std::string> script_;
    std::string scripted_folder_;
    bool scripted_folder_set_ = false;
    std::string dump_prefix_;
    static int dumps_;
    bool picking_ = false;
    Pick pick_;
#if defined(__APPLE__) && !LAUNCHER_IMPORTS
    bool picking_zip_ = false;
    Pick zip_pick_;
    bool importing_ = false;
    SDL_AtomicInt import_done_ = {0};
    std::thread import_thread_;
    std::string import_result_dir_;
    std::string import_result_err_;
    int import_saves_ = 0;
    bool import_was_zip_ = false;
#endif
    int result_ = -2;       // -2 running, -1 quit, else the game
    std::unique_ptr<launcher_text::Renderer> text_;
    SDL_Texture *backdrop_ = nullptr;
    std::string backdrop_dir_;
    bool backdrop_tried_ = false;
    bool keyboard_ = false;     // the last input was a key: the focus ring shows
    SDL_FingerID finger_ = 0;   // the finger whose tap is under way
    static constexpr SDL_TouchID kScriptTouch = 0x7E57;     // the test script's taps

    // A touch screen's finger (not a trackpad's, which also moves the mouse), or the test script's.
    static bool direct_touch(SDL_TouchID id)
    {
        return id == kScriptTouch || SDL_GetTouchDeviceType(id) == SDL_TOUCH_DEVICE_DIRECT;
    }
    float em_ = 14, density_ = 1;

    // The folder the game's files are read from (the backdrop too).
    std::string game_files_dir() const
    {
#if LAUNCHER_IMPORTS
        return game_data_dir();
#else
        return data_dir_;
#endif
    }

    bool make_window()
    {
        SDL_SetHint(SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES, "0");    // as the game's window (host.cpp)
        SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
        if (window_) SDL_SetWindowTitle(window_, "红色警戒 2 · 尤里的复仇");
#if LAUNCHER_IMPORTS
        else window_ = SDL_CreateWindow("红色警戒 2", 800, 600, SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
#else
        else {
            int init_w = 1240, init_h = 760;
            SDL_Rect usable = {0, 0, 0, 0};
            if (SDL_DisplayID disp = SDL_GetPrimaryDisplay(); disp && SDL_GetDisplayUsableBounds(disp, &usable) && usable.w > 0 && usable.h > 0) {
                int max_w = usable.w - 32, max_h = usable.h - 48;
                if (init_w > max_w || init_h > max_h) {
                    float s = fminf((float)max_w / init_w, (float)max_h / init_h);
                    init_w = (int)(init_w * s);
                    init_h = (int)(init_h * s);
                }
            }
            window_ = SDL_CreateWindow("红色警戒 2 · 尤里的复仇", init_w, init_h, SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE);
            if (window_) SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        }
#endif
        renderer_ = window_ ? SDL_CreateRenderer(window_, nullptr) : nullptr;
        if (!renderer_) {
            fprintf(stderr, "launcher: no window (%s): starting %s\n", SDL_GetError(), game_name(preferred_));
            if (window_) SDL_DestroyWindow(window_);
            window_ = nullptr;
            return false;
        }
        SDL_SetWindowMinimumSize(window_, 320, 240);
        text_.reset(new launcher_text::Renderer(renderer_));
        if (!text_->ok()) fprintf(stderr, "launcher: the fonts could not be loaded (%s)\n", SDL_GetError());
        return true;
    }

    // ---- what the folder holds ----------------------------------------------------
    void check()
    {
        for (int g = 0; g < 2; ++g) status_[g] = check_game(g);
        load_backdrop();
        for (int g = 0; g < 2; ++g)
            fprintf(stderr, "launcher: %s: %s: %s\n", game_name(g), status_[g].available ? "available" : "unavailable",
                    (status_[g].diagnostic.empty() ? status_[g].text : status_[g].diagnostic).c_str());
    }

    GameStatus check_game(int game)
    {
        GameStatus s;
        ra2build::Game g = build_game(game);
#if LAUNCHER_IMPORTS
        std::string dir = game_data_dir();
        std::string problem = gamefiles::imported_problem(dir, g);
        if (problem.empty()) {
            s.available = true, s.tone = good, s.text = "Ready";
        } else if (!gamefiles::is_dir(dir)) {
            s.text = "Import your game files first.";
        } else if (game == RA2_ENGINE_YR && gamefiles::imported_problem(dir, ra2build::Game::ra2).empty() &&
                   !gamefiles::missing_mix(dir, g).empty()) {
            s.tone = warn, s.text = "Not imported yet. Import Game Files and choose the folder with Yuri's Revenge.";
        } else {
            s.tone = warn, s.text = "Not ready: " + problem + ".";
        }
        return s;
#else
        std::string const &dir = data_dir_;
        if (dir.empty()) {
            s.tone = dim, s.text = "请先选择游戏资源目录";
            return s;
        }
        if (!gamefiles::is_dir(dir)) {
            s.tone = warn, s.text = "游戏目录不可用，请检查磁盘是否已挂载";
            return s;
        }
        std::string missing = gamefiles::missing_mix(dir, g);
        if (!missing.empty()) {
            bool base = gamefiles::missing_mix(dir, ra2build::Game::ra2).empty();
            s.tone = warn;
            s.diagnostic = game == RA2_ENGINE_YR && base ? "Not in this folder. Missing: " + missing
                                                         : "Not a Red Alert 2 folder. Missing: " + missing;
            s.text = game == RA2_ENGINE_YR && base ? "当前目录未包含尤里的复仇，缺少：" + missing
                                                   : "非红警 2 资源目录，缺少：" + missing;
            return s;
        }
        s.available = true;
        std::string digest;
        long long size = 0;
        std::string saved = settings_.get(g == ra2build::Game::yr ? "yr_game_exe" : "game_exe");
        if (!saved.empty() && gamefiles::check_exe(saved, digest, size, g) == gamefiles::Exe::supported) {
            s.tone = good, s.text = "已就绪 (" + std::string(ra2build::exe_name(g)) + ")";
            return s;
        }
        std::string installed = gamefiles::find_file(dir, ra2build::exe_name(g));
        switch (gamefiles::check_exe(installed, digest, size, g)) {
        case gamefiles::Exe::supported:
            s.tone = good, s.text = "已就绪 · 点击启动";
            break;
        case gamefiles::Exe::missing:
            s.tone = warn, s.text = "目录中缺少 " + std::string(ra2build::exe_name(g)) + "，启动时会提示指定";
            break;
        case gamefiles::Exe::other:
            s.tone = warn, s.text = std::string(ra2build::exe_name(g)) + " 版本不匹配 (" +
                                    gamefiles::exe_reason() + ")，启动时可重新指定";
            break;
        }
        return s;
#endif
    }

    // The game's shell backdrop from the folder (launcher_art.cpp), once per folder; the fallback without it.
    void load_backdrop()
    {
        std::string dir = game_files_dir();
        if (backdrop_tried_ && dir == backdrop_dir_) return;
        backdrop_tried_ = true;
        backdrop_dir_ = dir;
        if (backdrop_) SDL_DestroyTexture(backdrop_);
        backdrop_ = nullptr;
        const char *off = getenv("RA2_NATIVE_LAUNCHER_BACKDROP");
        if (off && !strcmp(off, "0")) {
            fprintf(stderr, "launcher: backdrop: the fallback (RA2_NATIVE_LAUNCHER_BACKDROP=0)\n");
            return;
        }
        if (dir.empty() || !gamefiles::is_dir(dir)) {
            fprintf(stderr, "launcher: backdrop: the fallback (no game folder)\n");
            return;
        }
        launcher_art::Image image;
        std::string why;
        Uint64 started = SDL_GetTicks();
        if (!launcher_art::load_backdrop(dir, image, why)) {
            fprintf(stderr, "launcher: backdrop: the fallback (%s)\n", why.c_str());
            return;
        }
        backdrop_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, image.w, image.h);
        if (backdrop_) {
            SDL_UpdateTexture(backdrop_, nullptr, image.rgba.data(), image.w * 4);
            SDL_SetTextureScaleMode(backdrop_, SDL_SCALEMODE_LINEAR);
        }
        fprintf(stderr, "launcher: backdrop: MNSCRNL.SHP %dx%d from ra2.mix (%llu ms)\n", image.w, image.h,
                (unsigned long long)(SDL_GetTicks() - started));
    }

    // ---- the folder ---------------------------------------------------------------
    std::string support_dir() const
    {
        std::string dir = settings_path_;
        size_t slash = dir.find_last_of("/\\");
        if (slash != std::string::npos) dir.resize(slash);
        return dir;
    }

    std::string local_game_data_dir() const
    {
        std::string base = support_dir();
        return base.empty() ? "" : base + "/GameData";
    }

    bool busy_importing() const
    {
#if defined(__APPLE__) && !LAUNCHER_IMPORTS
        return picking_ || picking_zip_ || importing_;
#else
        return picking_;
#endif
    }

    void apply_chosen_path(std::string chosen, char const *success_msg = nullptr)
    {
        // A trailing separator goes (Windows: either kind, not a drive's root "D:\"), as in the setup.
        while (chosen.size() > 1 && (chosen.back() == '/' || chosen.back() == '\\') && chosen[chosen.size() - 2] != ':')
            chosen.pop_back();
        std::string resolved = chosen;
        std::string missing = gamefiles::missing_mix(resolved, ra2build::Game::ra2);
        if (!missing.empty()) {
            std::string nested = gamefiles::find_game_dir(chosen, 2);
            if (!nested.empty()) {
                resolved = nested;
                missing.clear();
            }
        }
        if (!missing.empty()) {
            folder_note_ = "未找到有效的红警 2 目录（缺少 " + missing + "）。请拖入或选择含 ra2.mix 与 game.exe 的文件夹，或导入 .zip 压缩包。";
            folder_tone_ = bad;
            fprintf(stderr, "launcher: folder refused: missing %s\n", missing.c_str());
            return;
        }
        data_dir_ = resolved;
        folder_changed_ = true;
        guide_open_ = false;
        enh_open_ = false;
        settings_.set("data_dir", resolved.c_str());
        folder_note_.clear();
#if defined(__APPLE__) && !LAUNCHER_IMPORTS
        if (gamefiles::is_external_volume(resolved)) {
            folder_note_ = "已识别外接磁盘中的游戏目录！拔盘后将无法读取，建议点击「复制到本机」永久导入。";
            folder_tone_ = warn;
        } else if (success_msg && *success_msg) {
            folder_note_ = success_msg;
            folder_tone_ = good;
        }
#else
        if (success_msg && *success_msg) {
            folder_note_ = success_msg;
            folder_tone_ = good;
        }
#endif
        check();
        int g = status_[preferred_].available ? preferred_ : 1 - preferred_;
        if (status_[g].available) focus_ = g == RA2_ENGINE_YR ? "yr" : "ra2";
    }

#if defined(__APPLE__) && !LAUNCHER_IMPORTS
    void pick_zip()
    {
        if (busy_importing()) return;
        SDL_SetAtomicInt(&zip_pick_.done, 0);
        zip_pick_.path.clear();
        zip_pick_.error.clear();
        picking_zip_ = true;
        static const SDL_DialogFileFilter filters[] = {{"ZIP 压缩包", "zip"}};
        SDL_ShowOpenFileDialog(folder_picked, &zip_pick_, window_, filters, 1, nullptr, false);
    }

    void finish_zip_pick()
    {
        picking_zip_ = false;
        std::string chosen = zip_pick_.path;
        if (chosen.empty()) return;
        start_zip_import(chosen);
    }

    void start_zip_import(std::string const &zip_path)
    {
        if (busy_importing()) return;
        std::string sup = support_dir();
        std::string dst = local_game_data_dir();
        if (sup.empty() || dst.empty()) {
            folder_note_ = "无法确定应用数据目录，请手动解压后选择文件夹。";
            folder_tone_ = bad;
            return;
        }
        if (import_thread_.joinable()) import_thread_.join();
        importing_ = true;
        import_was_zip_ = true;
        import_saves_ = 0;
        import_result_dir_ = dst;
        import_result_err_.clear();
        SDL_SetAtomicInt(&import_done_, 0);
        guide_open_ = false;
        enh_open_ = false;
        folder_note_ = "正在后台解压并导入 ZIP 游戏包到本机（约需 10–30 秒），请稍候…";
        folder_tone_ = warn;
        fprintf(stderr, "launcher: importing zip %s -> %s\n", zip_path.c_str(), dst.c_str());
        import_thread_ = std::thread([this, zip_path, sup, dst]() {
            int saves = 0;
            import_result_err_ = gamefiles::extract_zip_and_import_mac(zip_path, sup, dst, &saves);
            import_saves_ = saves;
            SDL_SetAtomicInt(&import_done_, 1);
        });
    }

    void start_copy_to_local()
    {
        if (busy_importing() || data_dir_.empty()) return;
        std::string sup = support_dir();
        std::string dst = local_game_data_dir();
        if (sup.empty() || dst.empty() || data_dir_ == dst) return;
        if (import_thread_.joinable()) import_thread_.join();
        importing_ = true;
        import_was_zip_ = false;
        import_saves_ = 0;
        import_result_dir_ = dst;
        import_result_err_.clear();
        SDL_SetAtomicInt(&import_done_, 0);
        guide_open_ = false;
        enh_open_ = false;
        folder_note_ = "正在将游戏文件复制到本机应用目录（不改动原目录），请稍候…";
        folder_tone_ = warn;
        std::string src = data_dir_;
        fprintf(stderr, "launcher: copying folder %s -> %s\n", src.c_str(), dst.c_str());
        import_thread_ = std::thread([this, src, sup, dst]() {
            import_result_err_ = gamefiles::import_game_files(src, sup, dst, ra2build::Game::ra2, true, nullptr);
            int saves = 0;
            if (import_result_err_.empty()) saves = gamefiles::copy_windows_saves(src, sup);
            import_saves_ = saves;
            SDL_SetAtomicInt(&import_done_, 1);
        });
    }

    void finish_bg_import()
    {
        if (import_thread_.joinable()) import_thread_.join();
        importing_ = false;
        if (!import_result_err_.empty()) {
            folder_note_ = "导入失败：" + import_result_err_;
            folder_tone_ = bad;
            fprintf(stderr, "launcher: bg import failed: %s\n", import_result_err_.c_str());
            return;
        }
        data_dir_ = import_result_dir_;
        folder_changed_ = true;
        settings_.set("data_dir", data_dir_.c_str());
        std::string msg = import_was_zip_
            ? "ZIP 游戏包导入成功！已保存到本机目录，原压缩包现在可以安全删除。"
            : "已复制到本机应用目录！原外接硬盘/源目录现在可以安全拔出或移除。";
        if (import_saves_ > 0) msg += "（已同步迁移 " + std::to_string(import_saves_) + " 个 Windows 存档）";
        folder_note_ = msg;
        folder_tone_ = good;
        check();
        int g = status_[preferred_].available ? preferred_ : 1 - preferred_;
        if (status_[g].available) focus_ = g == RA2_ENGINE_YR ? "yr" : "ra2";
    }

    void auto_scan()
    {
        if (busy_importing()) return;
        std::string found = gamefiles::auto_scan_mac_game_dirs(support_dir());
        if (found.empty()) {
            folder_note_ = "未在下载/桌面/文稿/外接硬盘找到红警 2 目录。请把 Windows 文件夹或 .zip 直接拖入窗口，或点「导入教程」。";
            folder_tone_ = warn;
            return;
        }
        apply_chosen_path(found, "已自动扫描并加载本机游戏目录！");
    }
#endif

    void change_folder()
    {
        SDL_SetAtomicInt(&pick_.done, 0);
        pick_.path.clear();
        pick_.error.clear();
        picking_ = true;
        if (scripted_folder_set_) {
            scripted_folder_set_ = false;
            pick_.path = scripted_folder_;
#if LAUNCHER_IMPORTS
            if (!pick_.path.empty()) import_picked(&pick_, scripted_folder_.c_str());
#endif
            SDL_SetAtomicInt(&pick_.done, 1);
            return;
        }
#if LAUNCHER_IMPORTS
        folder_note_ = "Choose the folder with the game in the picker. Copying takes a minute or two.";
        folder_tone_ = dim;
        void *native = SDL_GetPointerProperty(SDL_GetWindowProperties(window_), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
        if (!native || !hostos::pick_import_folder(native, import_picked, &pick_)) {
            picking_ = false;
            folder_note_ = "The folder picker could not be shown.";
            folder_tone_ = bad;
        }
#else
        SDL_ShowOpenFolderDialog(folder_picked, &pick_, window_, gamefiles::is_dir(data_dir_) ? data_dir_.c_str() : nullptr, false);
#endif
    }

    void finish_pick()
    {
        picking_ = false;
        std::string chosen = pick_.path;
        fprintf(stderr, "launcher: folder chosen: %s\n", chosen.empty() ? "(cancelled)" : chosen.c_str());
        if (chosen.empty()) return;
#if LAUNCHER_IMPORTS
        folder_note_ = pick_.error.empty() ? "Imported from " + chosen + "." : "The import did not work: " + pick_.error + ".";
        folder_tone_ = pick_.error.empty() ? good : bad;
        if (!pick_.error.empty()) fprintf(stderr, "launcher: import failed: %s\n", pick_.error.c_str());
#else
        apply_chosen_path(chosen);
        return;
#endif
        check();
        int g = status_[preferred_].available ? preferred_ : 1 - preferred_;
        if (status_[g].available) focus_ = g == RA2_ENGINE_YR ? "yr" : "ra2";
    }

    void open_settings_folder()
    {
        std::string dir = settings_path_;
        size_t slash = dir.find_last_of("/\\");
        if (slash != std::string::npos) dir.resize(slash);
        std::string url = "file://";
#if defined(_WIN32)
        url += "/";
#endif
        for (char c : dir) {
            if (c == '\\') url += '/';
            else if (c == ' ') url += "%20";
            else url += c;
        }
        if (!gamefiles::is_dir(dir)) SDL_CreateDirectory(dir.c_str());
        bool ok = SDL_OpenURL(url.c_str());
        fprintf(stderr, "launcher: settings folder %s: %s\n", url.c_str(), ok ? "opened" : SDL_GetError());
    }

    // ---- input ----------------------------------------------------------------------
    void press(std::string const &id)
    {
        for (Button const &b : buttons_) {
            if (b.id != id) continue;
            if (!b.enabled) {
                fprintf(stderr, "launcher: %s is unavailable\n", id.c_str());
                return;
            }
        }
        fprintf(stderr, "launcher: pressed %s\n", id.c_str());
        if (id == "ra2" || id == "yr") {
            int game = id == "yr" ? RA2_ENGINE_YR : RA2_ENGINE_RA2;
            settings_.set("launcher", always_ ? "0" : "1");
            settings_.set("game", id.c_str());
            fprintf(stderr, "launcher: start %s%s\n", game_name(game), always_ ? " (directly from now on)" : "");
            result_ = game;
        } else if (id == "change" || id == "import") {
            change_folder();
        } else if (id == "recheck") {
            folder_note_.clear();
            check();
        } else if (id == "always") {
            always_ = !always_;
        } else if (id == "mac_enh") {
            guide_open_ = false;
            enh_open_ = !enh_open_;
        } else if (id == "import_guide") {
            enh_open_ = false;
            guide_open_ = !guide_open_;
#if defined(__APPLE__) && !LAUNCHER_IMPORTS
        } else if (id == "import_zip") {
            pick_zip();
        } else if (id == "auto_scan") {
            auto_scan();
        } else if (id == "copy_local") {
            start_copy_to_local();
#endif
        } else if (id == "enh_preset_mac") {
            apply_mac_preset(true);
        } else if (id == "enh_preset_orig") {
            apply_mac_preset(false);
        } else if (!id.compare(0, 8, "enh_row_")) {
            cycle_enh_option((size_t)atoi(id.c_str() + 8));
        } else if (id == "settings") {
            open_settings_folder();
        } else if (id == "quit") {
            fprintf(stderr, "launcher: quit\n");
            result_ = -1;
        }
    }

    const Button *at(float x, float y) const
    {
        for (Button const &b : buttons_)
            if (x >= b.rect.x && x < b.rect.x + b.rect.w && y >= b.rect.y && y < b.rect.y + b.rect.h) return &b;
        return nullptr;
    }

    void move_focus(int step)
    {
        std::vector<std::string> order;
        for (Button const &b : buttons_) if (b.enabled) order.push_back(b.id);
        if (order.empty()) return;
        size_t i = 0;
        while (i < order.size() && order[i] != focus_) ++i;
        i = i == order.size() ? 0 : (i + order.size() + step) % order.size();
        focus_ = order[i];
    }

    void handle(SDL_Event &e)
    {
        if (busy_importing()) {
            if (e.type == SDL_EVENT_QUIT) result_ = -1;
            return;
        }
        switch (e.type) {
        case SDL_EVENT_QUIT:
            result_ = -1;
            break;
#if !LAUNCHER_IMPORTS
        case SDL_EVENT_DROP_BEGIN:
            dragging_file_ = true;
            break;
        case SDL_EVENT_DROP_COMPLETE:
            dragging_file_ = false;
            break;
        case SDL_EVENT_DROP_FILE: {
            dragging_file_ = false;
            if (e.drop.data && *e.drop.data) {
                std::string dropped = e.drop.data;
                fprintf(stderr, "launcher: dropped %s\n", dropped.c_str());
#if defined(__APPLE__)
                if (gamefiles::is_file(dropped) && gamefiles::ends_with_ci(dropped, ".zip")) {
                    start_zip_import(dropped);
                    break;
                }
#endif
                apply_chosen_path(dropped, "已通过拖拽加载游戏目录！");
            }
            break;
        }
#endif
        // Touches are taken as fingers (lane P106 round 3): after a game has run, SDL makes no mouse
        // events from touches (the game's host turns them off for its own gestures), so the mouse events
        // SDL does make from touches are left alone and every touch screen tap comes here, once.
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED: {
            if (!direct_touch(e.tfinger.touchID)) break;
            int w = 0, h = 0;
            SDL_GetCurrentRenderOutputSize(renderer_, &w, &h);
            float x = e.tfinger.x * w, y = e.tfinger.y * h;     // (no logical presentation: render pixels)
            const Button *b = at(x, y);
            if (e.type == SDL_EVENT_FINGER_DOWN) {
                if (finger_) break;
                finger_ = e.tfinger.fingerID;
                pressed_ = b ? b->id : "";
                keyboard_ = false;
                break;
            }
            if (e.tfinger.fingerID != finger_) break;
            finger_ = 0;
            std::string id = e.type == SDL_EVENT_FINGER_UP && b && b->id == pressed_ ? b->id : "";
            pressed_.clear();
            fprintf(stderr, "launcher: tap at %.0f,%.0f: %s\n", x, y, id.empty() ? "no button" : id.c_str());
            if (!id.empty()) {
                if (b->enabled) focus_ = id;
                press(id);
            }
            break;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            if (e.motion.which == SDL_TOUCH_MOUSEID) break;
            keyboard_ = false;
            SDL_ConvertEventToRenderCoordinates(renderer_, &e);
            const Button *b = at(e.motion.x, e.motion.y);
            hover_ = b && b->enabled ? b->id : "";
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.button != SDL_BUTTON_LEFT || e.button.which == SDL_TOUCH_MOUSEID) break;
            SDL_ConvertEventToRenderCoordinates(renderer_, &e);
            if (const Button *b = at(e.button.x, e.button.y)) pressed_ = b->id;
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            if (e.button.button != SDL_BUTTON_LEFT || e.button.which == SDL_TOUCH_MOUSEID) break;
            SDL_ConvertEventToRenderCoordinates(renderer_, &e);
            const Button *b = at(e.button.x, e.button.y);
            std::string id = b && b->id == pressed_ ? b->id : "";
            pressed_.clear();
            if (!id.empty()) {
                if (b->enabled) focus_ = id;
                press(id);
            }
            break;
        }
        case SDL_EVENT_KEY_DOWN:
            if (e.key.mod & SDL_KMOD_GUI) {
                if (e.key.key == SDLK_Q || e.key.key == SDLK_W) {
                    press("quit");
                } else if (e.key.key == SDLK_F || e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) {
                    bool full = (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0;
                    SDL_SetWindowFullscreen(window_, !full);
                }
                break;
            }
            if (e.key.key == SDLK_TAB || e.key.key == SDLK_LEFT || e.key.key == SDLK_RIGHT || e.key.key == SDLK_UP ||
                e.key.key == SDLK_DOWN)
                keyboard_ = true;
            switch (e.key.key) {
            case SDLK_TAB: move_focus(e.key.mod & SDL_KMOD_SHIFT ? -1 : 1); break;
            case SDLK_RIGHT: case SDLK_DOWN: move_focus(1); break;
            case SDLK_LEFT: case SDLK_UP: move_focus(-1); break;
            case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: if (!focus_.empty()) press(focus_); break;
#if !LAUNCHER_IMPORTS
            case SDLK_ESCAPE:
                if (enh_open_) enh_open_ = false;
                else if (guide_open_) guide_open_ = false;
                else press("quit");
                break;
#endif
            default: break;
            }
            break;
        default:
            break;
        }
    }

    // A scripted action (tests) through the same events a player's input makes.
    void scripted(std::string const &action)
    {
        fprintf(stderr, "launcher: script %s\n", action.c_str());
        if (!action.compare(0, 7, "folder:")) {
            scripted_folder_ = action.substr(7);
            scripted_folder_set_ = true;
        } else if (!action.compare(0, 6, "click:")) {
            std::string id = action.substr(6);
            for (Button const &b : buttons_) {
                if (b.id != id) continue;
                float wx = 0, wy = 0;
                SDL_RenderCoordinatesToWindow(renderer_, b.rect.x + b.rect.w / 2, b.rect.y + b.rect.h / 2, &wx, &wy);
                SDL_Event e = {};
                e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
                e.button.windowID = SDL_GetWindowID(window_);
                e.button.button = SDL_BUTTON_LEFT;
                e.button.down = true;
                e.button.clicks = 1;
                e.button.x = wx, e.button.y = wy;
                SDL_PushEvent(&e);
                e.type = SDL_EVENT_MOUSE_BUTTON_UP;
                e.button.down = false;
                SDL_PushEvent(&e);
                return;
            }
            fprintf(stderr, "launcher: script: no button %s\n", id.c_str());
        } else if (!action.compare(0, 4, "tap:")) {
            // A finger's tap at the button's centre (the touch screen's path; the script's own touch id).
            std::string id = action.substr(4);
            int w = 0, h = 0;
            SDL_GetCurrentRenderOutputSize(renderer_, &w, &h);
            for (Button const &b : buttons_) {
                if (b.id != id || w <= 0 || h <= 0) continue;
                SDL_Event e = {};
                e.type = SDL_EVENT_FINGER_DOWN;
                e.tfinger.touchID = kScriptTouch;
                e.tfinger.fingerID = 1;
                e.tfinger.windowID = SDL_GetWindowID(window_);
                e.tfinger.x = (b.rect.x + b.rect.w / 2) / w;
                e.tfinger.y = (b.rect.y + b.rect.h / 2) / h;
                e.tfinger.pressure = 1;
                SDL_PushEvent(&e);
                e.type = SDL_EVENT_FINGER_UP;
                e.tfinger.pressure = 0;
                SDL_PushEvent(&e);
                return;
            }
            fprintf(stderr, "launcher: script: no button %s\n", id.c_str());
        } else if (action == "quit") {
            press("quit");
        } else if (!action.compare(0, 4, "key:")) {
            std::string name = action.substr(4);
            SDL_Event e = {};
            e.type = SDL_EVENT_KEY_DOWN;
            e.key.windowID = SDL_GetWindowID(window_);
            e.key.down = true;
            e.key.key = name == "return" ? SDLK_RETURN : name == "escape" ? SDLK_ESCAPE : name == "tab" ? SDLK_TAB : SDLK_UNKNOWN;
            SDL_PushEvent(&e);
        }
    }

    // ---- drawing (pixels; em_ is the page's em) ----------------------------------------------
    static SDL_FColor scaled(SDL_FColor c, float brightness, float alpha)
    {
        auto clamp = [](float v) { return v > 1 ? 1.0f : v; };
        return {clamp(c.r * brightness), clamp(c.g * brightness), clamp(c.b * brightness), c.a * alpha};
    }
    void fill(SDL_FRect const &r, SDL_FColor c)
    {
        SDL_SetRenderDrawColorFloat(renderer_, c.r, c.g, c.b, c.a);
        SDL_RenderFillRect(renderer_, &r);
    }
    // A convex polygon, its colour from top to bottom.
    void polygon(std::vector<SDL_FPoint> const &pts, SDL_FColor top, SDL_FColor bottom, float y0, float y1)
    {
        if (pts.size() < 3) return;
        auto colour = [&](float y) {
            float t = y1 > y0 ? (y - y0) / (y1 - y0) : 0;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            return SDL_FColor{top.r + (bottom.r - top.r) * t, top.g + (bottom.g - top.g) * t,
                              top.b + (bottom.b - top.b) * t, top.a + (bottom.a - top.a) * t};
        };
        std::vector<SDL_Vertex> v;
        for (size_t i = 1; i + 1 < pts.size(); ++i)
            for (SDL_FPoint const &p : {pts[0], pts[i], pts[i + 1]}) v.push_back({p, colour(p.y), {0, 0}});
        SDL_RenderGeometry(renderer_, nullptr, v.data(), (int)v.size(), nullptr, 0);
    }
    // A line of a given width (pixels) along the points.
    void stroke(std::vector<SDL_FPoint> const &pts, bool closed, float width, SDL_FColor c)
    {
        std::vector<SDL_Vertex> v;
        size_t n = pts.size(), segments = closed ? n : n - 1;
        for (size_t i = 0; i < segments; ++i) {
            SDL_FPoint a = pts[i], b = pts[(i + 1) % n];
            float dx = b.x - a.x, dy = b.y - a.y, len = sqrtf(dx * dx + dy * dy);
            if (len <= 0) continue;
            // extended by half the width at both ends, so corners close
            float ux = dx / len * width / 2, uy = dy / len * width / 2, nx = -uy, ny = ux;
            SDL_FPoint q[4] = {{a.x - ux + nx, a.y - uy + ny}, {b.x + ux + nx, b.y + uy + ny},
                               {b.x + ux - nx, b.y + uy - ny}, {a.x - ux - nx, a.y - uy - ny}};
            for (int k : {0, 1, 2, 0, 2, 3}) v.push_back({q[k], c, {0, 0}});
        }
        if (!v.empty()) SDL_RenderGeometry(renderer_, nullptr, v.data(), (int)v.size(), nullptr, 0);
    }
    // The mockup's buttons: corners cut at the top right and bottom left.
    static std::vector<SDL_FPoint> clipped(SDL_FRect r, float cut, float grow = 0)
    {
        float x0 = r.x - grow, y0 = r.y - grow, x1 = r.x + r.w + grow, y1 = r.y + r.h + grow;
        float c = cut + grow * 0.41f;
        return {{x0, y0}, {x1 - c, y0}, {x1, y0 + c}, {x1, y1}, {x0 + c, y1}, {x0, y1 - c}};
    }

    // Text, its top at y (the font's ascent below it).
    void text(Font f, float size, float x, float y, std::string const &s, SDL_FColor c, float tracking = 0)
    {
        text_->draw(f, size, x, y + text_->ascent(f, size), s, c, tracking);
    }
    static size_t utf8_char_len(unsigned char c)
    {
        if (c < 0x80) return 1;
        if (c >= 0xF0) return 4;
        if (c >= 0xE0) return 3;
        if (c >= 0xC0) return 2;
        return 1;
    }

    // UTF-8 + CJK-aware line wrapping: wraps cleanly on spaces for Latin words and per-glyph for CJK text.
    std::vector<std::string> wrap(Font f, float size, std::string const &s, float width)
    {
        std::vector<std::string> lines;
        std::string line;
        size_t i = 0;
        while (i < s.size()) {
            if (s[i] == '\n') {
                lines.push_back(line);
                line.clear();
                ++i;
                continue;
            }
            unsigned char c = (unsigned char)s[i];
            std::string token;
            if (c < 0x80) {
                if (c == ' ') {
                    if (!line.empty()) token = " ";
                    ++i;
                } else {
                    size_t start = i;
                    while (i < s.size() && (unsigned char)s[i] < 0x80 && s[i] != ' ' && s[i] != '\n') ++i;
                    token = s.substr(start, i - start);
                }
            } else {
                size_t len = utf8_char_len(c);
                if (i + len > s.size()) len = s.size() - i;
                token = s.substr(i, len);
                i += len;
            }
            if (token.empty()) continue;
            std::string tried = line + token;
            if (!line.empty() && text_->width(f, size, tried) > width) {
                lines.push_back(line);
                line = (token == " ") ? std::string() : token;
            } else {
                line = tried;
            }
        }
        if (!line.empty()) lines.push_back(line);
        if (lines.empty()) lines.push_back("");
        return lines;
    }

    // UTF-8-safe middle ellipsis for long paths (handles Chinese directory names cleanly).
    std::string fit(Font f, float size, std::string const &s, float width)
    {
        if (text_->width(f, size, s) <= width) return s;
        std::vector<size_t> pos;
        for (size_t i = 0; i < s.size();) {
            pos.push_back(i);
            i += utf8_char_len((unsigned char)s[i]);
        }
        pos.push_back(s.size());
        size_t n = pos.size() - 1;
        size_t keep = n;
        while (keep > 4) {
            --keep;
            size_t tail = keep * 2 / 3, head = keep - tail;
            std::string t = s.substr(0, pos[head]) + "\xE2\x80\xA6" + s.substr(pos[n - tail]);
            if (text_->width(f, size, t) <= width) return t;
        }
        return s.substr(0, pos[1]) + "\xE2\x80\xA6";
    }
    SDL_FColor tone_color(Tone t) const { return t == good ? kOk : t == warn ? kWarn : t == bad ? kBad : kDim; }

    void focus_ring(SDL_FRect r)
    {
        float o = 2 * density_;
        SDL_FRect f = {r.x - o, r.y - o, r.w + 2 * o, r.h + 2 * o};
        stroke({{f.x, f.y}, {f.x + f.w, f.y}, {f.x + f.w, f.y + f.h}, {f.x, f.y + f.h}}, true, 2 * density_, rgb(0xf2f2ee, 0.85f));
    }

    // A filled disc (for status indicator dots).
    void disc(float cx, float cy, float r, SDL_FColor c)
    {
        const int seg = 16;
        std::vector<SDL_FPoint> pts;
        pts.reserve(seg);
        for (int i = 0; i < seg; ++i)
            pts.push_back({cx + cosf(2 * kPi * i / seg) * r, cy + sinf(2 * kPi * i / seg) * r});
        polygon(pts, c, c, cy - r, cy + r);
    }

    // A game button: name, faction accent glow, specular bevel, status dot and tag; returns its height.
    float game_button(int game, float x, float y, float w, bool selected, bool last_played)
    {
        float em = em_;
        std::string id = game == RA2_ENGINE_YR ? "yr" : "ra2";
        GameStatus const &st = status_[game];
        SDL_FColor accent = game == RA2_ENGINE_YR ? kYr : kRed;
        float pl = 1.25f * em, pr = 1.05f * em, pt = 0.8f * em, pb = 0.72f * em;
        float name_size = 1.28f * em, status_size = 0.8f * em, status_line = status_size * 1.32f;
        std::string status = st.text;
        std::vector<std::string> lines = wrap(Font::ui, status_size, status, w - pl - pr - 0.9f * em);
        float h = pt + name_size * 1.26f + 0.22f * em + status_line * lines.size() + pb;
        SDL_FRect r = {x, y, w, h};
        buttons_.push_back({id, r, st.available});
        bool hot = st.available && (hover_ == id || pressed_ == id);
        float bright = hot ? 1.16f : selected ? 1.05f : 1.0f, alpha = st.available ? 1.0f : 0.48f;
        float cut = 0.95f * em;
        if ((selected || hot) && st.available) {     // luminous layered tactical glow
            float strength = selected ? 1.0f : 0.55f;
            for (int i = 9; i >= 1; --i) {
                float g = 1.35f * em * i / 9;
                float a = 0.42f * strength * (1 - (float)i / 10) * (1 - (float)i / 10) * 0.62f;
                stroke(clipped(r, cut, g), true, 1.35f * em / 9 + 1, {accent.r, accent.g, accent.b, a});
            }
        }
        SDL_FColor top_col = selected && st.available ? rgb(game == RA2_ENGINE_YR ? 0x3b2835 : 0x3a2a2d) : kSteelHi;
        SDL_FColor bot_col = selected && st.available ? rgb(game == RA2_ENGINE_YR ? 0x201822 : 0x201a1e) : kSteel;
        polygon(clipped(r, cut), scaled(top_col, bright, alpha), scaled(bot_col, bright, alpha), r.y, r.y + r.h);
        // Subtle brushed-metal top specular sheen inside the chamfered card
        polygon({{r.x + 0.35f * em, r.y + density_}, {r.x + r.w - cut, r.y + density_},
                 {r.x + r.w - cut + 0.25f * em, r.y + 0.35f * em}, {r.x + 0.35f * em, r.y + 0.35f * em}},
                rgb(0xffffff, 0.08f * alpha), rgb(0xffffff, 0.0f), r.y, r.y + 0.35f * em);
        if (selected && st.available)       // luminous left vertical accent bar
            polygon({{r.x, r.y}, {r.x + 0.34f * em, r.y}, {r.x + 0.34f * em, r.y + r.h - cut + 0.34f * em}, {r.x, r.y + r.h - cut}},
                    accent, scaled(accent, 0.72f, 1.0f), r.y, r.y + r.h);
        stroke(clipped(r, cut, -0.04f * em), true, (selected ? 0.11f : 0.08f) * em,
               scaled(selected && st.available ? accent : hot ? kFg : kEdge, bright, alpha));

        float ty = y + pt;
        text(Font::display_bold, name_size, x + pl, ty, game_label(game), scaled(kFg, bright, alpha), 0.04f);
        float sub_size = 0.63f * em;
        float sub_w = text_->width(Font::display, sub_size, game_sub_en(game), 0.12f);
        text(Font::display, sub_size, x + w - pr - sub_w, ty + 0.36f * em, game_sub_en(game), scaled(kDim, bright, alpha * 0.85f), 0.12f);
        ty += name_size * 1.26f + 0.22f * em;

        SDL_FColor sc = scaled(tone_color(st.tone), 1, alpha);
        if (st.tone == good && st.available) {
            float dr = 0.24f * em;
            disc(x + pl + dr, ty + status_size * 0.62f, dr * 1.9f, {kOk.r, kOk.g, kOk.b, 0.22f});
            disc(x + pl + dr, ty + status_size * 0.62f, dr, kOk);
        }
        float sx = (st.tone == good && st.available) ? x + pl + 0.82f * em : x + pl;
        for (std::string const &l : lines) {
            text(Font::ui, status_size, sx, ty, l, sc);
            ty += status_line;
        }
        if (last_played && st.available && st.tone == good) {
            std::string badge = "上次游玩";
            float bs = 0.66f * em;
            float bw = text_->width(Font::ui, bs, badge) + 0.85f * em;
            float bh = bs * 1.55f;
            SDL_FRect br = {x + w - pr - bw, y + h - pb - bh + 0.12f * em, bw, bh};
            fill(br, {accent.r, accent.g, accent.b, 0.24f});
            stroke({{br.x, br.y}, {br.x + br.w, br.y}, {br.x + br.w, br.y + br.h}, {br.x, br.y + br.h}},
                   true, density_, {accent.r, accent.g, accent.b, 0.72f});
            text(Font::ui, bs, br.x + 0.42f * em, br.y + 0.22f * em, badge, kFg);
        }
        if (keyboard_ && focus_ == id) focus_ring(r);
        return h;
    }

    // A small display-face button (the mockup's .sbtn); returns its width.
    float small_button(std::string const &id, float x, float y, std::string const &label, bool enabled, bool primary = false,
                       bool measure_only = false)
    {
        float size = 0.78f * em_;
        std::string shown = upper(label);
        float tw = text_->width(Font::display, size, shown, 0.1f);
        float w = tw + 2 * 0.82f * size, h = size * 1.25f + 2 * 0.52f * size;
        if (measure_only) return w;
        SDL_FRect r = {x, y, w, h};
        buttons_.push_back({id, r, enabled});
        bool hot = enabled && (hover_ == id || pressed_ == id);
        float alpha = enabled ? 1.0f : 0.48f;
        SDL_FColor top = primary ? scaled(kRed, hot ? 1.15f : 1.02f, alpha) : rgb(hot ? 0x444f5e : 0x2f3744, 0.82f * alpha);
        SDL_FColor bot = primary ? scaled(kRed, hot ? 0.92f : 0.78f, alpha) : rgb(hot ? 0x313946 : 0x202630, 0.88f * alpha);
        polygon({{r.x, r.y}, {r.x + r.w, r.y}, {r.x + r.w, r.y + r.h}, {r.x, r.y + r.h}}, top, bot, r.y, r.y + r.h);
        SDL_FColor border = primary ? kRed : hot ? kFg : kEdge;
        float b = fmaxf(density_, 0.09f * size);
        stroke({{r.x + b / 2, r.y + b / 2}, {r.x + r.w - b / 2, r.y + b / 2}, {r.x + r.w - b / 2, r.y + r.h - b / 2},
                {r.x + b / 2, r.y + r.h - b / 2}}, true, b, scaled(border, 1, alpha));
        text(Font::display, size, x + 0.82f * size, y + 0.52f * size + size * 0.08f, shown, scaled(kFg, 1, alpha), 0.1f);
        if (keyboard_ && focus_ == id) focus_ring(r);
        return w;
    }
    float small_button_height() const { return 0.78f * em_ * 1.25f + 2 * 0.52f * 0.78f * em_; }

    // The backdrop: the game's real MNSCRNL.SHP enhanced with crisp Retina tactical HUD rings & vignette.
    void paint_backdrop(float w, float h, bool first_run, float panel_x)
    {
        float left_w = panel_x > 0 ? panel_x : w * 0.62f;
        float cx = left_w * 0.50f, cy = h * 0.47f;
        if (backdrop_) {
            float tw = 0, th = 0;
            SDL_GetTextureSize(backdrop_, &tw, &th);
            float s = fmaxf(w / tw, h / th);
            SDL_FRect dst = {(w - tw * s) / 2, (h - th * s) / 2, tw * s, th * s};
            SDL_RenderTexture(renderer_, backdrop_, nullptr, &dst);
            // Cinematic edge vignette & subtle crimson tactical HUD overlay (preserves the real RA2 map art underneath)
            polygon({{0, 0}, {left_w, 0}, {left_w, h * 0.24f}, {0, h * 0.24f}}, rgb(0x06080c, 0.78f), rgb(0x06080c, 0.0f), 0, h * 0.24f);
            polygon({{0, h * 0.68f}, {left_w, h * 0.68f}, {left_w, h}, {0, h}}, rgb(0x06080c, 0.0f), rgb(0x06080c, 0.86f), h * 0.68f, h);
            polygon({{left_w - 4.5f * em_, 0}, {left_w, 0}, {left_w, h}, {left_w - 4.5f * em_, h}},
                    rgb(0x06080c, 0.0f), rgb(0x06080c, 0.0f), 0, h);
            // Soft shadow cast by the right command panel onto the radar map
            for (int i = 0; i < 6; ++i) {
                float sw = (6 - i) * 0.45f * em_;
                fill({left_w - sw, 0, sw, h}, rgb(0x040508, 0.14f));
            }
            // Subtle crisp HiDPI tactical grid & concentric radar range rings
            float step = fmaxf(28 * density_, left_w / 18.0f);
            SDL_FColor grid = rgb(0xc8d2de, 0.038f);
            for (float gx = step; gx < left_w; gx += step) fill({gx, 0, density_, h}, grid);
            for (float gy = step; gy < h; gy += step) fill({0, gy, left_w, density_}, grid);
            float max_r = fminf(left_w * 0.42f, h * 0.36f);
            for (int ri = 0; ri < 3; ++ri) {
                float rr = max_r * (0.42f + 0.29f * ri);
                std::vector<SDL_FPoint> circle;
                circle.reserve(128);
                for (int i = 0; i < 128; ++i)
                    circle.push_back({cx + cosf(2 * kPi * i / 128) * rr, cy + sinf(2 * kPi * i / 128) * rr});
                stroke(circle, true, density_, rgb(0xe03a2e, ri == 1 ? 0.26f : 0.15f));
            }
            stroke({{cx - max_r * 1.12f, cy}, {cx + max_r * 1.12f, cy}}, false, density_, rgb(0xe03a2e, 0.18f));
            stroke({{cx, cy - max_r * 1.12f}, {cx, cy + max_r * 1.12f}}, false, density_, rgb(0xe03a2e, 0.18f));
            // Small precision ticks along the outer radar ring
            for (int i = 0; i < 24; ++i) {
                float a = 2 * kPi * i / 24;
                float r0 = max_r * (i % 6 == 0 ? 0.92f : 0.96f), r1 = max_r * 1.03f;
                stroke({{cx + cosf(a) * r0, cy + sinf(a) * r0}, {cx + cosf(a) * r1, cy + sinf(a) * r1}},
                       false, (i % 6 == 0 ? 1.5f : 1.0f) * density_, rgb(0xf2c14e, i % 6 == 0 ? 0.38f : 0.18f));
            }
            return;
        }
        fill({0, 0, w, h}, rgb(0x090a0c));
        float radius = w * 0.7f;
        SDL_FColor stops[3] = {first_run ? rgb(0x1a1e24) : rgb(0x3a1d1b), rgb(0x15181d), rgb(0x090a0c)};
        float at[3] = {0, 0.55f * radius, radius};
        const int n = 72;
        std::vector<SDL_Vertex> v;
        for (int ring = 0; ring < 2; ++ring)
            for (int i = 0; i < n; ++i) {
                float a0 = 2 * kPi * i / n, a1 = 2 * kPi * (i + 1) / n;
                SDL_FPoint p[4] = {{cx + cosf(a0) * at[ring], cy + sinf(a0) * at[ring]},
                                   {cx + cosf(a1) * at[ring], cy + sinf(a1) * at[ring]},
                                   {cx + cosf(a1) * at[ring + 1], cy + sinf(a1) * at[ring + 1]},
                                   {cx + cosf(a0) * at[ring + 1], cy + sinf(a0) * at[ring + 1]}};
                SDL_FColor c[4] = {stops[ring], stops[ring], stops[ring + 1], stops[ring + 1]};
                for (int k : {0, 1, 2, 0, 2, 3}) v.push_back({p[k], c[k], {0, 0}});
            }
        SDL_RenderGeometry(renderer_, nullptr, v.data(), (int)v.size(), nullptr, 0);
        float step = fmaxf(14 * density_, w / 48), line = density_;
        SDL_FColor grid = rgb(0xa0aab9, 0.07f);
        for (float x = 0; x < w; x += step) fill({x, 0, line, h}, grid);
        for (float y = 0; y < h; y += step) fill({0, y, w, line}, grid);
        SDL_FColor ring = rgb(0xd8322a, 0.35f);
        for (float rr : {h * 0.14f, h * 0.26f, h * 0.38f}) {
            std::vector<SDL_FPoint> circle;
            for (int i = 0; i < 128; ++i) circle.push_back({cx + cosf(2 * kPi * i / 128) * rr, cy + sinf(2 * kPi * i / 128) * rr});
            stroke(circle, true, 1.2f * density_, ring);
        }
        stroke({{cx - h * 0.45f, cy}, {cx + h * 0.45f, cy}}, false, 1.2f * density_, ring);
        stroke({{cx, cy - h * 0.45f}, {cx, cy + h * 0.45f}}, false, 1.2f * density_, ring);
    }

    void draw()
    {
        int full_w = 0, full_h = 0;
        SDL_GetCurrentRenderOutputSize(renderer_, &full_w, &full_h);
        int window_w = 0, window_h = 0;
        SDL_GetWindowSize(window_, &window_w, &window_h);
        density_ = window_w > 0 ? (float)full_w / (float)window_w : 1;
        if (density_ < 0.5f) density_ = 1;
        float W = (float)full_w, H = (float)full_h;
        // The safe area (a phone's camera cut-out and rounded corners), in pixels.
        float ax = 0, ay = 0, aw = W, ah = H;
        SDL_Rect safe;
        if (SDL_GetWindowSafeArea(window_, &safe) && safe.w > 0 && safe.h > 0) {
            ax = safe.x * density_, ay = safe.y * density_, aw = safe.w * density_, ah = safe.h * density_;
            if (aw > W - ax) aw = W - ax;
            if (ah > H - ay) ah = H - ay;
        }
        float right_inset = W - (ax + aw);
        // The page's em: 14 points in an 800x600 window, between 10 and 18 points.
        float em_pt = fminf(aw / density_ / 57.0f, ah / density_ / 40.0f);
        em_pt = em_pt < 10 ? 10 : em_pt > 18 ? 18 : em_pt;
        em_ = em_pt * density_;
        float em = em_;
        buttons_.clear();
        bool first_run = LAUNCHER_IMPORTS ? !gamefiles::is_dir(game_files_dir()) : data_dir_.empty();

        // The panel geometry first so backdrop HUD centers cleanly in the left showcase area.
        bool phone = LAUNCHER_IMPORTS;
        float pw = (phone ? 25 : 25.5f) * em;
        if (pw > aw * 0.58f) pw = aw * 0.58f;
        float px0 = ax + aw - pw;

        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        fill({0, 0, W, H}, kInk);
        paint_backdrop(W, H, first_run, px0);

        SDL_FRect panel = {px0, 0, W - px0, H};
        polygon({{panel.x, 0}, {W, 0}, {W, H}, {panel.x, H}}, rgb(0x161b23, 0.94f), rgb(0x0a0d12, 0.97f), 0, H);
        // Subtle metallic bevel edge + crimson-to-gold vertical tactical highlight bar
        fill({panel.x - 0.14f * em, 0, 0.14f * em, H}, rgb(0x4c5868, 0.85f));
        polygon({{panel.x - 0.18f * em, 0}, {panel.x + 0.04f * em, 0}, {panel.x + 0.04f * em, 5.5f * em}, {panel.x - 0.18f * em, 5.5f * em}},
                kRed, kGold, 0, 5.5f * em);
        float pad_t = (phone ? 1.2f : 1.85f) * em + ay, pad_l = (phone ? 1.6f : 1.9f) * em, pad_r = (phone ? 1.6f : 1.9f) * em;
        float pad_b = (phone ? 1.0f : 1.5f) * em;
        float x = panel.x + pad_l, cw = ax + aw - pad_r - x;
        float gap = (phone ? 0.6f : 0.85f) * em;
        float y = pad_t;
        (void)right_inset;

        text(Font::display_bold, 2.05f * em, x, y, "红色警戒 2", kFg, 0.04f);
        y += 2.05f * em + 0.25f * em;
        polygon({{x, y}, {x + 5.2f * em, y}, {x + 4.8f * em, y + 0.14f * em}, {x, y + 0.14f * em}}, kRed, kGold, y, y + 0.14f * em);
        y += 0.42f * em;
        text(Font::display, 0.76f * em, x, y, "MACOS 原生指挥中心 · HD RETINA", kDim, 0.09f);
        y += 0.76f * em * 1.25f + gap + 0.25f * em;

        float sbh = small_button_height();

        if (enh_open_) {
            // Built-in Chinese macOS Resolution & Enhancements panel (persists directly into settings & INIs!)
            text(Font::display_bold, 0.98f * em, x, y, "高清分辨率与界面增强", kFg, 0.03f);
            float bw = small_button("mac_enh", 0, 0, "返回主面板", true, false, true);
            small_button("mac_enh", x + cw - bw, y - 0.15f * em, "返回主面板", true);
            y += sbh + 0.4f * em;

            float pbx = x;
            pbx += small_button("enh_preset_mac", pbx, y, "Mac 推荐超清", true, true) + 0.45f * em;
            small_button("enh_preset_orig", pbx, y, "原版经典", true, false);
            y += sbh + 0.48f * em;

            auto const &opts = enh_options();
            float row_h = 1.48f * em;
            float row_size = 0.75f * em;
            for (size_t i = 0; i < opts.size(); ++i) {
                std::string rid = "enh_row_" + std::to_string(i);
                SDL_FRect rr = {x, y, cw, row_h};
                buttons_.push_back({rid, rr, true});
                bool hot = hover_ == rid || pressed_ == rid;
                bool is_res = !strcmp(opts[i].key, "resolution") || !strcmp(opts[i].key, "enh_scaling");
                fill(rr, hot ? rgb(0x3a4554, 0.82f) : is_res ? rgb(0x2b2229, 0.78f) : rgb(0x1f252f, 0.68f));
                if (is_res) fill({rr.x, rr.y, 0.2f * em, rr.h}, kGold);
                stroke({{rr.x, rr.y}, {rr.x + rr.w, rr.y}, {rr.x + rr.w, rr.y + rr.h}, {rr.x, rr.y + rr.h}}, true,
                       density_, hot ? kRed : is_res ? rgb(0xe8b959, 0.65f) : rgb(0x465262, 0.65f));
                text(Font::ui, row_size, x + 0.55f * em, y + 0.34f * em, opts[i].label, is_res ? kFg : kDim);
                std::string val = enh_current_name(opts[i]);
                float vw = text_->width(Font::display, row_size, val, 0.02f);
                text(Font::display, row_size, x + cw - 0.55f * em - vw, y + 0.34f * em, val, hot ? kOk : is_res ? kGold : kFg, 0.02f);
                if (keyboard_ && focus_ == rid) focus_ring(rr);
                y += row_h + 0.2f * em;
            }
        } else if (guide_open_) {
            // Embedded Chinese Windows-to-Mac Game Files Import Guide
            text(Font::display_bold, 0.98f * em, x, y, "Windows 游戏文件导入指南", kFg, 0.03f);
            float bw = small_button("import_guide", 0, 0, "返回主面板", true, false, true);
            small_button("import_guide", x + cw - bw, y - 0.15f * em, "返回主面板", true);
            y += sbh + 0.55f * em;

            struct GuideStep { const char *badge; const char *title; const char *body; };
            static const GuideStep steps[] = {
                {"01", "找到 Windows 原版游戏目录",
                 "Steam 正版合集位于 steamapps\\common\\Command & Conquer Red Alert II；硬盘版请找直接包含 ra2.mix 和 game.exe 的文件夹（尤里复仇另需 ra2md.mix、gamemd.exe）。"},
                {"02", "拷到 Mac（任选一种方式）",
                 "用 U 盘 / 移动硬盘整目录拷到 Mac，或直接在 Windows 压缩成 .zip 通过微信 / 网盘 / AirDrop 传到 Mac（无需手动解压）。"},
                {"03", "一键导入直接开玩",
                 "把游戏文件夹或 .zip 压缩包直接拖进本窗口即可！插着 U 盘/移动硬盘时可点「自动扫描」并「复制到本机」，之后拔盘也能永久游玩。"},
                {"04", "存档与中文汉化说明",
                 "导入 ZIP 或复制到本机时会自动迁移目录内的 Windows 存档（SAVE*.SAV），且原目录全程只读不修改。游戏内语言由你导入的资源/汉化包决定。"},
            };
            float tsize = 0.80f * em, bsize = 0.72f * em, bline = bsize * 1.42f;
            for (auto const &st : steps) {
                std::vector<std::string> blines = wrap(Font::ui, bsize, st.body, cw - 1.35f * em);
                float ch = 0.65f * em + tsize * 1.3f + blines.size() * bline + 0.55f * em;
                SDL_FRect cr = {x, y, cw, ch};
                fill(cr, rgb(0x1e242e, 0.76f));
                fill({cr.x, cr.y, 0.22f * em, cr.h}, kGold);
                stroke({{cr.x, cr.y}, {cr.x + cr.w, cr.y}, {cr.x + cr.w, cr.y + cr.h}, {cr.x, cr.y + cr.h}}, true,
                       density_, rgb(0x465262, 0.65f));
                text(Font::display_bold, tsize, x + 0.68f * em, y + 0.42f * em,
                     std::string(st.badge) + "  " + st.title, kGold, 0.03f);
                float by = y + 0.42f * em + tsize * 1.35f;
                for (size_t i = 0; i < blines.size(); ++i)
                    text(Font::ui, bsize, x + 0.68f * em, by + i * bline, blines[i], kDim);
                y += ch + 0.42f * em;
            }
            y += 0.25f * em;
#if defined(__APPLE__) && !LAUNCHER_IMPORTS
            float gbx = x;
            gbx += small_button("auto_scan", gbx, y, "立即自动扫描", !busy_importing(), true) + 0.4f * em;
            gbx += small_button("import_zip", gbx, y, "导入 ZIP…", !busy_importing()) + 0.4f * em;
            small_button("change", gbx, y, "选择目录…", !busy_importing());
            y += sbh + 0.5f * em;
#endif
        } else {
            // The game the player would start: the focused game button, else the game played last.
            int selected = focus_ == "yr" ? RA2_ENGINE_YR : focus_ == "ra2" ? RA2_ENGINE_RA2
                           : status_[preferred_].available ? preferred_ : status_[1 - preferred_].available ? 1 - preferred_ : -1;
            for (int g = 0; g < 2; ++g) {
                y += game_button(g, x, y, cw, g == selected, g == preferred_);
                y += 0.55f * em;
            }
            y += gap - 0.5f * em;

            if (first_run) {
                std::string note = LAUNCHER_IMPORTS
                    ? "请导入您拷贝到“文件”中的红警 2 游戏目录。"
                    : "把 Windows 红警 2 / 尤里复仇文件夹或 .zip 压缩包直接拖入窗口即可导入；也可点击下方「自动扫描」查找外接硬盘/下载目录。";
                float size = 0.80f * em;
                std::vector<std::string> lines = wrap(Font::ui, size, note, cw - 0.9f * size);
                float nh = lines.size() * size * 1.38f;
                fill({x, y, 0.2f * size, nh}, kRed);
                for (size_t i = 0; i < lines.size(); ++i) text(Font::ui, size, x + 0.9f * size, y + i * size * 1.38f, lines[i], kDim);
                y += nh + gap;
            } else {
                float size = 0.78f * em, line = size * 1.35f;
#if LAUNCHER_IMPORTS
                text(Font::ui, size, x, y, "游戏资源", kDim);
                text(Font::mono, size, x, y + line + 0.25f * size, "已导入应用目录", kFg);
#else
                text(Font::ui, size, x, y, "游戏资源目录（支持直接拖入文件夹或 .zip 更换）", kDim);
                text(Font::mono, size, x, y + line + 0.25f * size, fit(Font::mono, size, data_dir_, cw), kFg);
#endif
                y += 2 * line + 0.25f * size + gap * 0.85f;
            }
            if (!folder_note_.empty()) {
                float size = 0.78f * em;
                std::vector<std::string> lines = wrap(Font::ui, size, folder_note_, cw);
                if (lines.size() > 4) lines.resize(4);
                for (size_t i = 0; i < lines.size(); ++i) text(Font::ui, size, x, y + i * size * 1.35f, lines[i], tone_color(folder_tone_));
                y += lines.size() * size * 1.35f + gap * 0.8f;
            }
#if LAUNCHER_IMPORTS
            small_button("import", x, y, "导入游戏文件…", !picking_, first_run);
            y += sbh + gap * 0.85f;
#elif defined(__APPLE__)
            bool busy = busy_importing();
            float bx = x;
            bx += small_button("change", bx, y, first_run ? "选择目录…" : "更换目录…", !busy, first_run) + 0.38f * em;
            bx += small_button("import_zip", bx, y, "导入 ZIP…", !busy) + 0.38f * em;
            if (first_run) {
                small_button("auto_scan", bx, y, "自动扫描", !busy);
            } else if (!local_game_data_dir().empty() && data_dir_ != local_game_data_dir()) {
                small_button("copy_local", bx, y, "复制到本机", !busy, gamefiles::is_external_volume(data_dir_));
            } else {
                small_button("recheck", bx, y, "重新检测", !busy);
            }
            y += sbh + 0.42f * em;
            float bx2 = x;
            bx2 += small_button("mac_enh", bx2, y, "画质与增强设置", !busy) + 0.38f * em;
            bx2 += small_button("import_guide", bx2, y, "Windows 导入教程", !busy) + 0.38f * em;
            if (!first_run && !local_game_data_dir().empty() && data_dir_ != local_game_data_dir())
                small_button("recheck", bx2, y, "重新检测", !busy);
            y += sbh + gap * 0.85f;
#else
            float bx = x;
            bx += small_button("change", bx, y, first_run ? "选择游戏目录…" : "更换目录…", !picking_, first_run) + 0.45f * em;
            if (!first_run) bx += small_button("recheck", bx, y, "重新检测", !picking_) + 0.45f * em;
            small_button("mac_enh", bx, y, first_run ? "Mac 增强设置" : "增强设置", !picking_);
            y += sbh + gap * 0.85f;
#endif

            if (!first_run) {
                // "Start directly next time": the box and its label are one button.
                float size = 0.8f * em, box = size;
                std::string label = "下次直接进入游戏（跳过启动器）";
                std::string hint = LAUNCHER_IMPORTS ? "在主菜单退出游戏后可重新回到此界面。"
                                                    : "使用 --launcher 参数或改配置 launcher=1 可重新显示。";
                std::vector<std::string> hints = wrap(Font::ui, 0.7f * em, hint, cw - box - 0.6f * size);
                float rh = size * 1.35f + hints.size() * 0.7f * em * 1.35f;
                SDL_FRect row = {x, y, cw, rh};
                buttons_.push_back({"always", row, true});
                bool hot = hover_ == "always";
                SDL_FRect b = {x, y + 0.15f * size, box, box};
                fill(b, always_ ? kRed : rgb(0x3a424d, hot ? 0.9f : 0.6f));
                stroke({{b.x, b.y}, {b.x + b.w, b.y}, {b.x + b.w, b.y + b.h}, {b.x, b.y + b.h}}, true, 0.08f * size,
                       always_ ? kRed : hot ? kFg : kEdge);
                if (always_)
                    stroke({{b.x + 0.22f * box, b.y + 0.52f * box}, {b.x + 0.42f * box, b.y + 0.72f * box}, {b.x + 0.8f * box, b.y + 0.28f * box}},
                           false, 0.13f * box, kFg);
                text(Font::ui, size, x + box + 0.6f * size, y, label, hot ? kFg : kDim);
                for (size_t i = 0; i < hints.size(); ++i)
                    text(Font::ui, 0.7f * em, x + box + 0.6f * size, y + size * 1.35f + i * 0.7f * em * 1.35f, hints[i], rgb(0xa9adb3, 0.75f));
                if (keyboard_ && focus_ == "always") focus_ring(row);
                y += rh + gap;
            }
        }

#if !LAUNCHER_IMPORTS
        // The foot, at the bottom: Settings Folder and Quit.
        float fy = H - pad_b - sbh - (H - (ay + ah));
        if (fy < y) fy = y;
        small_button("settings", x, fy, "打开配置目录", true);
        float qw = small_button("quit", 0, 0, "退出", true, false, true);
        small_button("quit", x + cw - qw, fy, "退出", true);
#endif

        // Top-left Mission Status Pill + Bottom-left Mac HD Controls & Active Profile Card.
        float lsize = 0.75f * em;
        float lx = ax + 1.85f * em, lw = fminf(30.0f * em, px0 - lx - 1.85f * em);
        if (lw > 12 * lsize) {
            std::string cur_res = settings_.get("resolution");
            if (cur_res.empty()) cur_res = "1920x1200";
            std::string hd_txt = settings_.get("enh_hdvehicles");
            if (hd_txt == "3") hd_txt = "3x 超清";
            else if (hd_txt == "2") hd_txt = "2x 高清";
            else hd_txt = "原版";
            std::string ui_txt = settings_.get("enh_uisize");
            if (ui_txt.empty()) ui_txt = "1";
            std::string mode_txt = settings_.get("enh_controls") == "modern" ? "现代左选右攻" : "经典原版";

            // Top-left chamfered status pill
            float pill_h = 3.25f * em;
            SDL_FRect pill = {lx, ay + 1.4f * em, fminf(lw, 27.5f * em), pill_h};
            float pcut = 0.65f * em;
            polygon(clipped(pill, pcut), rgb(0x13171f, 0.84f), rgb(0x0b0e13, 0.90f), pill.y, pill.y + pill.h);
            fill({pill.x, pill.y, 0.24f * em, pill.h - pcut}, kRed);
            stroke(clipped(pill, pcut), true, density_, rgb(0x5b6776, 0.58f));
            float pr = 0.24f * em;
            disc(pill.x + 1.05f * em, pill.y + 1.02f * em, pr * 1.9f, {kOk.r, kOk.g, kOk.b, 0.22f});
            disc(pill.x + 1.05f * em, pill.y + 1.02f * em, pr, kOk);
            text(Font::display_bold, 0.80f * em, pill.x + 1.65f * em, pill.y + 0.55f * em,
                 "APPLE SILICON 原生 ARM64 · 1:1 双引擎", kFg, 0.04f);
            std::string sc_txt = settings_.get("enh_scaling");
            std::string sc_label = (sc_txt == "ultra") ? "Metal 极致锐化" : (sc_txt == "superhd") ? "Metal FSR 超清" : "锐利像素";
            std::string spec = cur_res + " · " + sc_label + " · 3D 载具 " + hd_txt;
            text(Font::ui, 0.72f * em, pill.x + 1.05f * em, pill.y + 1.82f * em, spec, kGold);

#if !LAUNCHER_IMPORTS
            // Bottom-left chamfered Mac controls & HD summary glass card
            float card_w = fminf(lw, 28.5f * em);
            float gsize = 0.74f * em, gline = gsize * 1.52f;
            float pad = 1.0f * em;
            std::vector<std::pair<std::string, int>> raw_tips = {
                {"双指滑动：平移战场   ·   双指捏合：视野缩放 (0.5x–3x)", 0},
                {"Cmd + 左键：等效右键   ·   Option + 滚轮：精细缩放", 0},
                {"Cmd + F / 回车：无边框全屏   ·   Cmd + +/-/0：缩放重置", 0},
                {"画质引擎：" + sc_label + " · " + cur_res + " · 侧边栏 " + ui_txt + "x", 1},
            };
            std::vector<std::pair<std::string, int>> tip_lines;
            for (auto const &rt : raw_tips) {
                for (auto const &wl : wrap(Font::ui, gsize, rt.first, card_w - pad * 2))
                    tip_lines.push_back({wl, rt.second});
            }
            float card_h = pad * 1.85f + 1.55f * em + tip_lines.size() * gline;
            float cy0 = ay + ah - pad_b - card_h;
            if (cy0 > pill.y + pill.h + 1.2f * em) {
                SDL_FRect cr = {lx, cy0, card_w, card_h};
                float ccut = 0.8f * em;
                polygon(clipped(cr, ccut), rgb(0x131720, 0.86f), rgb(0x0a0d12, 0.92f), cr.y, cr.y + cr.h);
                polygon({{cr.x, cr.y}, {cr.x + cr.w - ccut, cr.y}, {cr.x + cr.w - ccut, cr.y + 0.16f * em}, {cr.x, cr.y + 0.16f * em}},
                        kRed, kGold, cr.y, cr.y + 0.16f * em);
                stroke(clipped(cr, ccut), true, density_, rgb(0x5b6776, 0.65f));
                text(Font::display_bold, 0.84f * em, cr.x + pad, cr.y + pad * 0.72f, "MAC 触控板与快捷键速览", kFg, 0.05f);
                float div_y = cr.y + pad * 0.72f + 1.22f * em;
                fill({cr.x + pad, div_y, cr.w - pad * 2, density_}, rgb(0x5b6776, 0.35f));
                float ty = div_y + 0.45f * em;
                for (size_t i = 0; i < tip_lines.size(); ++i) {
                    SDL_FColor c = tip_lines[i].second ? kOk : kDim;
                    text(Font::ui, gsize, cr.x + pad, ty + i * gline, tip_lines[i].first, c);
                }
            }
#endif
        }

        // Visual drag-and-drop overlay when dragging a Windows folder or .zip over the window.
        if (dragging_file_) {
            fill({0, 0, W, H}, rgb(0x070a0f, 0.78f));
            float bw = fminf(W * 0.62f, 36.0f * em), bh = 11.0f * em;
            SDL_FRect box = {(W - bw) * 0.5f, (H - bh) * 0.5f, bw, bh};
            float cut = 1.1f * em;
            polygon(clipped(box, cut), rgb(0x1a1e28, 0.94f), rgb(0x10131a, 0.96f), box.y, box.y + box.h);
            stroke(clipped(box, cut), true, 2.2f * density_, kGold);
            std::string title = "松开鼠标即可导入 Windows 游戏文件";
            std::string sub = "支持直接拖入游戏文件夹、game.exe / ra2.mix 或 .zip 压缩包";
            float tw = text_->width(Font::display_bold, 1.35f * em, title, 0.04f);
            float sw = text_->width(Font::ui, 0.86f * em, sub, 0.02f);
            text(Font::display_bold, 1.35f * em, box.x + (box.w - tw) * 0.5f, box.y + 3.1f * em, title, kGold, 0.04f);
            text(Font::ui, 0.86f * em, box.x + (box.w - sw) * 0.5f, box.y + 6.0f * em, sub, kFg, 0.02f);
        }
    }

    void dump()
    {
        if (dump_prefix_.empty() || !renderer_) return;
        SDL_Surface *shot = SDL_RenderReadPixels(renderer_, nullptr);
        if (!shot) return;
        std::string path = dump_prefix_ + "-" + std::to_string(dumps_++) + ".bmp";
        if (SDL_SaveBMP(shot, path.c_str())) fprintf(stderr, "launcher: screen %s\n", path.c_str());
        SDL_DestroySurface(shot);
    }
};

}  // namespace

int Screen::dumps_ = 0;     // numbered across showings (iOS: again after Exit Game)

bool game_ready(int game, std::string const &data_dir)
{
#if LAUNCHER_IMPORTS
    (void)data_dir;
    return gamefiles::missing_mix(game_data_dir(), build_game(game)).empty();
#else
    return gamefiles::is_dir(data_dir) && gamefiles::missing_mix(data_dir, build_game(game)).empty();
#endif
}

Choice run(int preferred, std::string const &data_dir, Settings const &settings, std::string const &settings_path,
           SDL_Window *window)
{
    Screen screen(preferred == RA2_ENGINE_YR ? RA2_ENGINE_YR : RA2_ENGINE_RA2, data_dir, settings, settings_path);
    return screen.run(window);
}

}  // namespace launcher
