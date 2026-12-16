// SPDX-License-Identifier: GPL-3.0-or-later
// The combined app's launcher (lane P106, issue #9; launcher.hpp). One file for the Mac, Windows and
// iOS: SDL's renderer, its built-in 8x8 debug font at whole-pixel scales, rectangles for buttons. The
// game folder is checked with the first-run setup's own checks (game_files.hpp): the MIX files each
// game needs, and its game.exe or gamemd.exe (a build the port cannot read is named; the game then
// asks for a supported one, as before). Mouse, touch (SDL's mouse events from touches) and keys
// (Tab and the arrows move, Return or Space press, Escape quits on the Mac and Windows).
//
// Tests (tests/launcher.py): RA2_NATIVE_LAUNCHER_INPUT="<action>;<action>;..." runs actions a few
// frames apart through the same event path ('|' starts the next showing's actions): click:<button> (a click at the button's centre:
// ra2, yr, change, recheck, import, always, settings, quit), key:<return|escape|tab>,
// folder:<path> (answers the next folder dialog; empty cancels), wait. RA2_NATIVE_LAUNCHER_DUMP=<prefix>
// writes the screen to <prefix>-<n>.bmp before each action and when the launcher ends.
#include "launcher.hpp"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#include "engine_api.h"
#include "game_files.hpp"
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

const char *game_name(int game) { return game == RA2_ENGINE_YR ? "Yuri's Revenge" : "Red Alert 2"; }
ra2build::Game build_game(int game) { return game == RA2_ENGINE_YR ? ra2build::Game::yr : ra2build::Game::ra2; }

#if LAUNCHER_IMPORTS
std::string game_data_dir() { return hostos::settings_dir() + "/GameData"; }
#endif

struct Color { Uint8 r, g, b; };
const Color kBackground = {0x14, 0x17, 0x1c}, kText = {0xe8, 0xe8, 0xe8}, kDim = {0x8f, 0x98, 0xa3},
            kGood = {0x7c, 0xd0, 0x8a}, kWarn = {0xe8, 0xc0, 0x5a}, kBad = {0xf0, 0x86, 0x76},
            kButton = {0x2b, 0x33, 0x40}, kButtonHover = {0x38, 0x44, 0x56}, kButtonOff = {0x1f, 0x23, 0x29},
            kTextOff = {0x5e, 0x65, 0x6e}, kFocus = {0xe0, 0xb0, 0x40}, kPrimary = {0x2e, 0x4a, 0x6e},
            kPrimaryHover = {0x3a, 0x5c, 0x88};

enum Tone { good, warn, bad, dim };

struct GameStatus {
    bool available = false;
    Tone tone = bad;
    std::string text;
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

std::vector<std::string> wrap(std::string const &text, int width)
{
    std::vector<std::string> lines;
    if (width < 4) width = 4;
    size_t at = 0;
    while (at < text.size()) {
        size_t newline = text.find('\n', at);
        size_t end = newline == std::string::npos ? text.size() : newline;
        if ((int)(end - at) > width) {
            size_t cut = text.rfind(' ', at + width);
            end = cut != std::string::npos && cut > at ? cut : at + width;
        }
        lines.push_back(text.substr(at, end - at));
        at = end;
        while (at < text.size() && (text[at] == ' ' || text[at] == '\n')) {
            if (text[at] == '\n') { ++at; break; }
            ++at;
        }
    }
    return lines;
}

// A long path with its middle left out.
std::string fit(std::string const &text, int width)
{
    if ((int)text.size() <= width || width < 8) return text;
    int tail = (width - 3) * 2 / 3, head = width - 3 - tail;
    return text.substr(0, head) + "..." + text.substr(text.size() - tail);
}

// Text the debug font can draw (printable ASCII).
std::string ascii(std::string const &text)
{
    std::string out;
    for (unsigned char c : text) out += (c >= 32 && c < 127) || c == '\n' ? (char)c : '?';
    return out;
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
    int result_ = -2;       // -2 running, -1 quit, else the game
    float cell_ = 16;
    int scale_ = 2;

    bool make_window()
    {
        SDL_SetHint(SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES, "0");    // as the game's window (host.cpp)
        SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
        if (window_) SDL_SetWindowTitle(window_, "RA2");
#if LAUNCHER_IMPORTS
        else window_ = SDL_CreateWindow("RA2", 800, 600, SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
#else
        else window_ = SDL_CreateWindow("RA2", 800, 600, SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE);
#endif
        renderer_ = window_ ? SDL_CreateRenderer(window_, nullptr) : nullptr;
        if (!renderer_) {
            fprintf(stderr, "launcher: no window (%s): starting %s\n", SDL_GetError(), game_name(preferred_));
            if (window_) SDL_DestroyWindow(window_);
            window_ = nullptr;
            return false;
        }
        SDL_SetWindowMinimumSize(window_, 320, 240);
        return true;
    }

    // ---- what the folder holds ----------------------------------------------------
    void check()
    {
        for (int g = 0; g < 2; ++g) status_[g] = check_game(g);
        for (int g = 0; g < 2; ++g)
            fprintf(stderr, "launcher: %s: %s: %s\n", game_name(g), status_[g].available ? "available" : "unavailable",
                    status_[g].text.c_str());
    }

    GameStatus check_game(int game)
    {
        GameStatus s;
        ra2build::Game g = build_game(game);
#if LAUNCHER_IMPORTS
        std::string dir = game_data_dir();
        std::string problem = gamefiles::imported_problem(dir, g);
        if (problem.empty()) {
            s.available = true, s.tone = good, s.text = "Ready.";
        } else if (!gamefiles::is_dir(dir)) {
            s.text = "Not imported yet: use Import Game Files below.";
        } else if (game == RA2_ENGINE_YR && gamefiles::imported_problem(dir, ra2build::Game::ra2).empty() &&
                   !gamefiles::missing_mix(dir, g).empty()) {
            s.text = "Its files are not imported yet: Import Game Files and choose the folder with Yuri's Revenge.";
        } else {
            s.text = "Not ready: " + problem + ".";
        }
        return s;
#else
        std::string const &dir = data_dir_;
        if (dir.empty()) {
            s.tone = dim, s.text = "Choose the game folder first.";
            return s;
        }
        if (!gamefiles::is_dir(dir)) {
            s.text = "The game folder is not available. Is its drive connected?";
            return s;
        }
        std::string missing = gamefiles::missing_mix(dir, g);
        if (!missing.empty()) {
            bool base = gamefiles::missing_mix(dir, ra2build::Game::ra2).empty();
            s.text = game == RA2_ENGINE_YR && base ? "Not installed in this folder: missing " + missing + "."
                                                   : "Not a Red Alert 2 folder: missing " + missing + ".";
            return s;
        }
        s.available = true;
        std::string digest;
        long long size = 0;
        std::string saved = settings_.get(g == ra2build::Game::yr ? "yr_game_exe" : "game_exe");
        if (!saved.empty() && gamefiles::check_exe(saved, digest, size, g) == gamefiles::Exe::supported) {
            s.tone = good, s.text = "Ready (" + std::string(ra2build::exe_name(g)) + " from " + saved + ").";
            return s;
        }
        std::string installed = gamefiles::find_file(dir, ra2build::exe_name(g));
        switch (gamefiles::check_exe(installed, digest, size, g)) {
        case gamefiles::Exe::supported:
            s.tone = good, s.text = "Ready.";
            break;
        case gamefiles::Exe::missing:
            s.tone = warn, s.text = "No " + std::string(ra2build::exe_name(g)) + " in this folder: the game will ask for one.";
            break;
        case gamefiles::Exe::other:
            s.tone = warn, s.text = std::string(ra2build::exe_name(g)) + " is a build the port cannot read (" +
                                    gamefiles::exe_reason() + "): the game will ask for a supported one.";
            break;
        }
        return s;
#endif
    }

    // ---- the folder ---------------------------------------------------------------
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
        // A trailing separator goes (Windows: either kind, not a drive's root "D:\"), as in the setup.
        while (chosen.size() > 1 && (chosen.back() == '/' || chosen.back() == '\\') && chosen[chosen.size() - 2] != ':')
            chosen.pop_back();
        std::string missing = gamefiles::missing_mix(chosen, ra2build::Game::ra2);
        if (!missing.empty()) {
            folder_note_ = chosen + " is not a Red Alert 2 folder: missing " + missing +
                           ". Choose the folder with ra2.mix and game.exe.";
            folder_tone_ = bad;
            fprintf(stderr, "launcher: folder refused: missing %s\n", missing.c_str());
            return;
        }
        data_dir_ = chosen;
        folder_changed_ = true;
        settings_.set("data_dir", chosen.c_str());
        folder_note_.clear();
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
        if (picking_) {
            if (e.type == SDL_EVENT_QUIT) result_ = -1;
            return;
        }
        switch (e.type) {
        case SDL_EVENT_QUIT:
            result_ = -1;
            break;
        case SDL_EVENT_MOUSE_MOTION: {
            SDL_ConvertEventToRenderCoordinates(renderer_, &e);
            const Button *b = at(e.motion.x, e.motion.y);
            hover_ = b && b->enabled ? b->id : "";
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.button != SDL_BUTTON_LEFT) break;
            SDL_ConvertEventToRenderCoordinates(renderer_, &e);
            if (const Button *b = at(e.button.x, e.button.y)) pressed_ = b->id;
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            if (e.button.button != SDL_BUTTON_LEFT) break;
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
            switch (e.key.key) {
            case SDLK_TAB: move_focus(e.key.mod & SDL_KMOD_SHIFT ? -1 : 1); break;
            case SDLK_RIGHT: case SDLK_DOWN: move_focus(1); break;
            case SDLK_LEFT: case SDLK_UP: move_focus(-1); break;
            case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: if (!focus_.empty()) press(focus_); break;
#if !LAUNCHER_IMPORTS
            case SDLK_ESCAPE: press("quit"); break;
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

    // ---- drawing --------------------------------------------------------------------
    void fill(SDL_FRect const &r, Color c)
    {
        SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, 255);
        SDL_RenderFillRect(renderer_, &r);
    }
    void outline(SDL_FRect r, Color c, float width)
    {
        SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, 255);
        for (int i = 0; i < (int)width; ++i) {
            SDL_RenderRect(renderer_, &r);
            r.x += 1, r.y += 1, r.w -= 2, r.h -= 2;
        }
    }
    // Text at a whole multiple of the 8x8 font: each glyph cell is 8 * scale pixels.
    void text(float x, float y, std::string const &s, int scale, Color c)
    {
        SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, 255);
        SDL_SetRenderScale(renderer_, (float)scale, (float)scale);
        SDL_RenderDebugText(renderer_, floorf(x / scale), floorf(y / scale), ascii(s).c_str());
        SDL_SetRenderScale(renderer_, 1, 1);
    }
    Color tone_color(Tone t) const { return t == good ? kGood : t == warn ? kWarn : t == bad ? kBad : kDim; }

    void button(std::string const &id, SDL_FRect r, std::string const &label, bool enabled, bool primary = false)
    {
        buttons_.push_back({id, r, enabled});
        bool hot = enabled && (hover_ == id || pressed_ == id);
        Color bg = !enabled ? kButtonOff : primary ? (hot ? kPrimaryHover : kPrimary) : (hot ? kButtonHover : kButton);
        fill(r, bg);
        if (enabled && focus_ == id) outline(r, kFocus, (float)scale_);
        int s = primary ? (3 * scale_ + 1) / 2 : scale_;
        while (s > 1 && label.size() * 8 * s > r.w - 2 * scale_ * 4) --s;
        float tw = (float)(label.size() * 8 * s), th = 8.0f * s;
        text(r.x + (r.w - tw) / 2, r.y + (r.h - th) / 2, label, s, enabled ? kText : kTextOff);
    }

    void draw()
    {
        int full_w = 0, full_h = 0;
        SDL_GetCurrentRenderOutputSize(renderer_, &full_w, &full_h);
        float density = SDL_GetWindowPixelDensity(window_);
        if (density < 1) density = 1;
        fill({0, 0, (float)full_w, (float)full_h}, kBackground);
        // The page keeps to the window's safe area (a phone's camera cut-out and rounded corners).
        float ax = 0, ay = 0;
        int w = full_w, h = full_h;
        SDL_Rect safe;
        if (SDL_GetWindowSafeArea(window_, &safe) && safe.w > 0 && safe.h > 0) {
            int window_w = 0, window_h = 0;
            SDL_GetWindowSize(window_, &window_w, &window_h);
            float k = window_w > 0 ? (float)full_w / (float)window_w : density;     // pixels per window unit
            ax = safe.x * k, ay = safe.y * k;
            w = (int)(safe.w * k), h = (int)(safe.h * k);
            if (w > full_w - ax) w = (int)(full_w - ax);
            if (h > full_h - ay) h = (int)(full_h - ay);
        }
        // About 12 points a glyph; never under 16 pixels where a point is a pixel; smaller when the
        // window is too small for the page (48 x 32 glyph cells).
        int s = (int)lroundf(12 * density / 8);
        if (density < 1.5f && s < 2) s = 2;
        while (s > 1 && (w < 8 * s * 48 || h < 8 * s * 32)) --s;
        if (s < 1) s = 1;
        scale_ = s;
        cell_ = 8.0f * s;
        float c = cell_;
        int cols = (int)(w / c) - 2;
        if (cols > 66) cols = 66;
        float colw = cols * c, x0 = ax + floorf((w - colw) / 2);
        buttons_.clear();

        std::vector<std::string> note = wrap(folder_note_, cols);
        if (note.size() > 4) note.resize(4);
#if LAUNCHER_IMPORTS
        std::vector<std::string> again = wrap("Shown again after Exit Game in the main menu.", cols - 3);
#else
        std::vector<std::string> again = wrap("Shown again with --launcher, or launcher=1 in the settings.", cols - 3);
#endif
        if (again.size() > 3) again.resize(3);
        std::vector<std::string> legal = wrap("Unofficial: not affiliated with or endorsed by Electronic Arts. "
                                              "Uses your own copy of the game.", cols);
        if (legal.size() > 3) legal.resize(3);
        float sb = 2.5f * c;
        // The page's height (in cells), so it is centred.
        float total = 3 + 1 + 3.5f + 4.5f + 1.5f + 1.25f * note.size() + 0.25f + 2.5f + 1.25f + 2 + 1.25f * again.size() + 0.75f;
#if !LAUNCHER_IMPORTS
        total += 2.5f + 1;
#endif
        total += 1.25f * legal.size();
        float y = ay + (h > total * c ? floorf((h - total * c) / 2) : 0);

        text(x0, y, "RA2", s * 2, kText);
        text(x0 + 8 * c, y + 0.5f * c, cols >= 56 ? "Red Alert 2 and Yuri's Revenge: choose a game" : "Choose a game", s, kDim);
        y += 3 * c;
        float gap = 2 * c, bw = floorf((colw - gap) / 2), bh = 3.5f * c;
        for (int g = 0; g < 2; ++g) {
            float bx = x0 + g * (bw + gap);
            button(g == RA2_ENGINE_YR ? "yr" : "ra2", {bx, y, bw, bh}, game_name(g), status_[g].available, true);
            std::vector<std::string> lines = wrap(status_[g].text, (int)(bw / c));
            for (size_t i = 0; i < lines.size() && i < 3; ++i)
                text(bx, y + bh + (0.5f + 1.25f * i) * c, lines[i], s,
                     status_[g].available || status_[g].tone == dim ? tone_color(status_[g].tone) : kBad);
        }
        y += bh + 4.5f * c + c;

#if LAUNCHER_IMPORTS
        text(x0, y, "Game files:", s, kText);
        text(x0 + 12 * c, y, fit("copied into the app (about 1 GB a game)", cols - 12), s, kDim);
#else
        text(x0, y, "Game folder:", s, kText);
        text(x0 + 13 * c, y, data_dir_.empty() ? "(none chosen yet)" : fit(data_dir_, cols - 13), s, data_dir_.empty() ? kDim : kText);
#endif
        y += 1.5f * c;
        for (size_t i = 0; i < note.size(); ++i) text(x0, y + 1.25f * i * c, note[i], s, tone_color(folder_tone_));
        y += (1.25f * note.size() + 0.25f) * c;
#if LAUNCHER_IMPORTS
        button("import", {x0, y, 22 * c, sb}, "Import Game Files...", !picking_);
#else
        button("change", {x0, y, 20 * c, sb}, data_dir_.empty() ? "Choose Folder..." : "Change Folder...", !picking_);
        button("recheck", {x0 + 21 * c, y, 14 * c, sb}, "Check Again", !picking_ && !data_dir_.empty());
#endif
        y += sb + 1.25f * c;

        // "Start directly next time": a box and its label, one button.
        std::string always = "Start directly next time (skip this screen)";
        SDL_FRect row = {x0, y, (float)(always.size() + 3) * c, 2 * c};
        if (row.w > colw) row.w = colw;
        buttons_.push_back({"always", row, true});
        SDL_FRect box = {x0 + 0.25f * c, y + 0.25f * c, 1.5f * c, 1.5f * c};
        fill(box, hover_ == "always" ? kButtonHover : kButton);
        if (focus_ == "always") outline(box, kFocus, (float)s);
        if (always_) fill({box.x + 0.4f * c, box.y + 0.4f * c, 0.7f * c, 0.7f * c}, kFocus);
        text(x0 + 2.5f * c, y + 0.5f * c, fit(always, cols - 3), s, kText);
        y += 2 * c;
        for (size_t i = 0; i < again.size(); ++i) text(x0 + 2.5f * c, y + 1.25f * i * c, again[i], s, kDim);
        y += (1.25f * again.size() + 0.75f) * c;
#if !LAUNCHER_IMPORTS
        button("settings", {x0, y, 20 * c, sb}, "Settings Folder", true);
        button("quit", {x0 + colw - 10 * c, y, 10 * c, sb}, "Quit", true);
        y += sb + 1.0f * c;
#endif
        for (size_t i = 0; i < legal.size(); ++i) text(x0, y + 1.25f * i * c, legal[i], s, kDim);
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
