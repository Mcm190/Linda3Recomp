// The PC options, opened in the game with Escape, F1 or L3 + R3. Written for this game; PSXRecomp only offers the contract
// (psx_menu_host.h) through which it pauses, draws, passes input on and changes settings.
//
// event() and is_open() run on the main thread, draw() on the thread with the OpenGL context: `lock_` guards what both use.
#include "canvas.hpp"

#include "gpu_gl_renderer.h"
#include "internal_resolution.h"
#include "memcard.h"
#include "psx_keybinds.h"
#include "psx_menu_host.h"
#include "psx_sdl.h"
#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <span>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

extern "C" {
extern const unsigned char linda3_icon[];  // made from launcher/art by CMake
extern const unsigned linda3_icon_size;
}

namespace menu {
namespace {

constexpr Color kBack{10, 13, 20, 250}, kSide{17, 22, 33, 255}, kRow{38, 47, 68, 255}, kText{232, 236, 244}, kSoft{150, 160, 182}, kAccent{240, 146, 60},
    kDark{16, 16, 20}, kTrack{52, 61, 84, 255};

// --- what is saved: options.ini beside the program ------------------------------------------------------------------------------
struct Options {
    int window = 0;          // 0 window, 1 borderless, 2 exclusive
    int resolution = 2160;   // lines; PSX_IR_DISPLAY: the screen's
    int stretch = 0;         // 1: the 4:3 picture is stretched to 16:9
    int vsync = 1;
    int volume = 100;
    int pad_background = 0;  // 1: the controller also works while another window is in front
    int width = 0, height = 0;  // the window's; 0: not chosen yet
};
struct Choice { int value; const char *name; };
constexpr Choice kWindow[] = {{0, "Window"}, {1, "Full screen (borderless)"}, {2, "Full screen (exclusive)"}};
constexpr Choice kResolution[] = {{PSX_IR_DISPLAY, "Match screen"}, {240, "Original (240p)"}, {480, "480p"}, {720, "720p"}, {1080, "1080p"}, {1440, "1440p"}, {2160, "4K (2160p)"}};
constexpr Choice kVsync[] = {{0, "Off"}, {1, "On"}, {-1, "Adaptive"}, {2, "Variable refresh (VRR)"}};
constexpr Choice kOnOff[] = {{0, "Off"}, {1, "On"}};
constexpr int kHeights[] = {480, 720, 960, 1080, 1440, 2160};

// The buttons of a digital pad; the game has no use for the sticks. `pad` is the name in input.ini.
struct Button { int key; const char *name, *pad, *pad_default; };
constexpr Button kButtons[] = {
    {PSX_KB_UP, "Up", "up", "dpup"}, {PSX_KB_DOWN, "Down", "down", "dpdown"}, {PSX_KB_LEFT, "Left", "left", "dpleft"}, {PSX_KB_RIGHT, "Right", "right", "dpright"},
    {PSX_KB_CIRCLE, "Circle (confirm)", "circle", "b"}, {PSX_KB_CROSS, "Cross (cancel)", "cross", "a"}, {PSX_KB_TRIANGLE, "Triangle", "triangle", "y"}, {PSX_KB_SQUARE, "Square", "square", "x"},
    {PSX_KB_L1, "L1", "l1", "leftshoulder"}, {PSX_KB_R1, "R1", "r1", "rightshoulder"}, {PSX_KB_L2, "L2", "l2", "lefttrigger"}, {PSX_KB_R2, "R2", "r2", "righttrigger"},
    {PSX_KB_START, "Start", "start", "start"}, {PSX_KB_SELECT, "Select", "select", "back"}};
constexpr int kButtonCount = static_cast<int>(std::size(kButtons));

struct Layout { const char *name; SDL_Scancode key[kButtonCount]; };
constexpr Layout kLayouts[] = {
    {"Arrow keys", {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_S, SDL_SCANCODE_A,
                    SDL_SCANCODE_Q, SDL_SCANCODE_W, SDL_SCANCODE_E, SDL_SCANCODE_R, SDL_SCANCODE_RETURN, SDL_SCANCODE_BACKSPACE}},
    {"WASD", {SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_J, SDL_SCANCODE_K, SDL_SCANCODE_I, SDL_SCANCODE_U,
              SDL_SCANCODE_Q, SDL_SCANCODE_E, SDL_SCANCODE_1, SDL_SCANCODE_3, SDL_SCANCODE_RETURN, SDL_SCANCODE_TAB}}};

enum Tab { kGame, kDisplay, kSound, kKeyboard, kController, kSaves, kTabs };
constexpr const char *kTabNames[] = {"Game", "Display", "Sound", "Keyboard", "Controller", "Saves"};

struct Row {
    std::string name, value, hint;
    std::function<void(int)> change;  // left and right
    std::function<void()> act;        // Enter
    float level = -1;                 // 0 to 1: drawn as a bar
};

// Where options.ini and PSXRecomp's own files are: beside the program, or the game folder that the launcher chose.
fs::path program_folder() {
    const char *p = SDL_getenv_unsafe("PSX_DATA_DIR");  // (SDL_getenv has the variables from when SDL started)
    if (!p || !*p) p = SDL_GetBasePath();
    return p ? fs::path(reinterpret_cast<const char8_t *>(p)) : fs::path();
}

const char *name_of(std::span<const Choice> list, int value) {
    for (const Choice &c : list)
        if (c.value == value) return c.name;
    return "Custom";
}
int step(std::span<const Choice> list, int value, int by) {
    const int n = static_cast<int>(list.size());
    int at = 0;
    for (int i = 0; i < n; ++i)
        if (list[i].value == value) at = i;
    return list[(at + by + n) % n].value;
}

class Menu {
public:
    int attach(SDL_Window *window, const PsxMenuHost *host) {
        std::lock_guard l(lock_);
        window_ = window, host_ = host;
        if (SDL_Surface *icon = SDL_LoadPNG_IO(SDL_IOFromConstMem(linda3_icon, linda3_icon_size), true)) SDL_SetWindowIcon(window_, icon), SDL_DestroySurface(icon);
        if (!load_gl()) return 0;
        if (!read_options()) {
            for (int i = 0; i < kButtonCount; ++i) bind(i, kLayouts[0].key[i]);
            psx_keybinds_save();
            write_options();
        }
        read_pad();
        apply_pad_background();
        apply_video();
        apply_shape(), apply_movie_shape();
        if (options_.window == 0 && options_.width) SDL_SetWindowSize(window_, options_.width, options_.height);
        host_->session_set(PSX_MENU_SESSION_VOLUME, options_.volume);
        return 1;
    }

    void detach() {
        std::lock_guard l(lock_);
        if (texture_) glDeleteTextures(1, &texture_);
        if (program_) gl.DeleteProgram(program_);
        if (array_) gl.DeleteVertexArrays(1, &array_);
        texture_ = program_ = array_ = 0;
        shown_w_ = shown_h_ = 0;
        dirty_ = true;
        open_ = leaving_ = false;
    }

    int is_open() {
        std::lock_guard l(lock_);
        // The key that closed the menu must not reach the game: it stays closed off until nothing is held.
        if (leaving_ && !anything_held()) leaving_ = false;
        return open_ || leaving_;
    }

    void set_open(int open) {
        std::lock_guard l(lock_);
        open ? show() : hide();
    }

    int event(const SDL_Event &e) {
        std::lock_guard l(lock_);
        track_pads(e);
        if (e.type == SDL_EVENT_WINDOW_RESIZED && options_.window == 0 && !(SDL_GetWindowFlags(window_) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED))) {
            options_.width = e.window.data1, options_.height = e.window.data2;
            write_options();
            if (open_ && tab_ == kDisplay && capture_ < 0) fill();
        }
        if (!open_) {
            if (leaving_) return e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && (e.key.scancode == SDL_SCANCODE_ESCAPE || e.key.scancode == SDL_SCANCODE_F1)) return show(), 1;
            if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && sticks_pressed(e)) return show(), 1;
            return 0;
        }
        dirty_ = true;
        if (capture_ >= 0) return captured(e);
        switch (e.type) {
        case SDL_EVENT_KEY_DOWN: key(e.key.scancode, e.key.repeat); return 1;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN: pad(static_cast<SDL_GamepadButton>(e.gbutton.button)); return 1;
        case SDL_EVENT_MOUSE_MOTION: point(e.motion.x, e.motion.y, false); return 1;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.button == SDL_BUTTON_LEFT) point(e.button.x, e.button.y, true);
            else if (e.button.button == SDL_BUTTON_RIGHT) hide();
            return 1;
        case SDL_EVENT_MOUSE_WHEEL: move(e.wheel.y > 0 ? -1 : 1); return 1;
        case SDL_EVENT_KEY_UP: case SDL_EVENT_GAMEPAD_BUTTON_UP: case SDL_EVENT_MOUSE_BUTTON_UP: case SDL_EVENT_GAMEPAD_AXIS_MOTION: case SDL_EVENT_TEXT_INPUT: return 1;
        default: return 0;  // the window's own events
        }
    }

    void draw(int w, int h) {
        std::lock_guard l(lock_);
        if (!open_ || w < 64 || h < 64) return;
        if (dirty_ || w != shown_w_ || h != shown_h_) paint(w, h);
        present(w, h);
    }

private:
    // --- options ---
    // False when the menu has never written the file: another launcher can have made it, with some of the options.
    bool read_options() {
        bool ours = false;
        std::ifstream f(program_folder() / "options.ini");
        for (std::string l; std::getline(f, l);) {
            const auto eq = l.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = l.substr(0, eq);
            const int v = std::atoi(l.c_str() + eq + 1);
            ours = ours || k == "width";
            if (k == "window") options_.window = std::clamp(v, 0, 2);
            if (k == "resolution" && psx_ir_value_valid(v)) options_.resolution = v;
            if (k == "stretch_16_9") options_.stretch = v != 0;
            if (k == "vsync") options_.vsync = std::clamp(v, -1, 2);
            if (k == "width") options_.width = v >= 320 && v <= 16384 ? v : 0;
            if (k == "height") options_.height = v >= 240 && v <= 16384 ? v : 0;
            if (k == "pad_background") options_.pad_background = v != 0;
            if (k == "volume") options_.volume = std::clamp(v, 0, 100);
        }
        if (!options_.width || !options_.height) options_.width = options_.height = 0;
        return ours;
    }
    void write_options() const {
        std::ofstream(program_folder() / "options.ini", std::ios::trunc)
            << "window=" << options_.window << "\nresolution=" << options_.resolution << "\nstretch_16_9=" << options_.stretch << "\nvsync=" << options_.vsync
            << "\nvolume=" << options_.volume << "\npad_background=" << options_.pad_background << "\nwidth=" << options_.width << "\nheight=" << options_.height << "\n";
    }
    void apply_video() {
        PsxHostVideoSettings v{};
        host_->video_get(&v);
        v.fullscreen = options_.window, v.internal_resolution = options_.resolution, v.vsync = options_.vsync;
        host_->video_apply(&v);
    }
    void apply_pad_background() { SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, options_.pad_background ? "1" : "0", SDL_HINT_OVERRIDE); }
    // The renderer keeps movies at a base shape of their own. Changing that one drops the picture held behind the menu, so it waits
    // until the menu closes.
    void apply_shape() { gl_renderer_set_display_aspect(options_.stretch ? 16 : 4, options_.stretch ? 9 : 3); }
    void apply_movie_shape() { gl_renderer_set_base_aspect(options_.stretch ? 16 : 4, options_.stretch ? 9 : 3); }
    void window_height(int h) { SDL_SetWindowSize(window_, options_.stretch ? h * 16 / 9 : h * 4 / 3, h); }

    // --- opening and closing ---
    void show() {
        open_ = dirty_ = true, leaving_ = false, capture_ = -1;
        note_.clear();
        cursor_was_ = SDL_CursorVisible();
        SDL_ShowCursor();
        host_->set_paused(1);
        fill();
    }
    void hide() {
        if (!open_) return;
        open_ = false, leaving_ = true, capture_ = -1;
        apply_movie_shape();
        if (!cursor_was_) SDL_HideCursor();
        host_->set_paused(0);
    }
    bool anything_held() const {
        int n = 0;
        const auto *keys = SDL_GetKeyboardState(&n);
        for (const SDL_Scancode k : {SDL_SCANCODE_ESCAPE, SDL_SCANCODE_F1, SDL_SCANCODE_RETURN, SDL_SCANCODE_KP_ENTER, SDL_SCANCODE_SPACE})
            if (k < n && keys[k]) return true;
        for (const SDL_JoystickID id : pads_)
            if (SDL_Gamepad *g = SDL_GetGamepadFromID(id))
                for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
                    if (SDL_GetGamepadButton(g, static_cast<SDL_GamepadButton>(b))) return true;
        return false;
    }
    void track_pads(const SDL_Event &e) {
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && std::find(pads_.begin(), pads_.end(), e.gbutton.which) == pads_.end()) pads_.push_back(e.gbutton.which);
        if (e.type == SDL_EVENT_GAMEPAD_REMOVED) std::erase(pads_, e.gdevice.which);
    }
    static bool sticks_pressed(const SDL_Event &e) {
        const auto b = static_cast<SDL_GamepadButton>(e.gbutton.button);
        if (b != SDL_GAMEPAD_BUTTON_LEFT_STICK && b != SDL_GAMEPAD_BUTTON_RIGHT_STICK) return false;
        SDL_Gamepad *g = SDL_GetGamepadFromID(e.gbutton.which);
        return g && SDL_GetGamepadButton(g, b == SDL_GAMEPAD_BUTTON_LEFT_STICK ? SDL_GAMEPAD_BUTTON_RIGHT_STICK : SDL_GAMEPAD_BUTTON_LEFT_STICK);
    }

    // --- moving about ---
    void key(SDL_Scancode k, bool repeat) {
        switch (k) {
        case SDL_SCANCODE_UP: move(-1); break;
        case SDL_SCANCODE_DOWN: move(1); break;
        case SDL_SCANCODE_LEFT: change(-1); break;
        case SDL_SCANCODE_RIGHT: change(1); break;
        case SDL_SCANCODE_TAB: go(tab_ + (SDL_GetModState() & SDL_KMOD_SHIFT ? -1 : 1)); break;
        case SDL_SCANCODE_Q: case SDL_SCANCODE_PAGEUP: go(tab_ - 1); break;
        case SDL_SCANCODE_E: case SDL_SCANCODE_PAGEDOWN: go(tab_ + 1); break;
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: if (!repeat) act(); break;
        case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_F1: if (!repeat) hide(); break;
        default: break;
        }
    }
    void pad(SDL_GamepadButton b) {
        switch (b) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: move(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: move(1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: change(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: change(1); break;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: go(tab_ - 1); break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: go(tab_ + 1); break;
        case SDL_GAMEPAD_BUTTON_SOUTH: act(); break;
        case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_START: hide(); break;
        default: break;
        }
    }
    void go(int tab) { tab_ = (tab + kTabs) % kTabs, row_ = top_ = 0, note_.clear(), fill(); }
    void move(int by) { row_ = (row_ + by + static_cast<int>(rows_.size())) % static_cast<int>(rows_.size()), note_.clear(); }
    void change(int by) {
        if (const auto f = rows_[row_].change) f(by), fill();  // a copy: fill() replaces the rows
    }
    void act() {
        const Row r = rows_[row_];
        if (r.act) r.act();
        else if (r.change) r.change(1);
        if (open_) fill();
    }
    void point(float wx, float wy, bool click) {
        const float d = SDL_GetWindowPixelDensity(window_), x = wx * d, y = wy * d;
        for (const Spot &s : spots_) {
            if (x < s.x || y < s.y || x >= s.x + s.w || y >= s.y + s.h) continue;
            if (s.tab >= 0) {
                if (click) go(s.tab);
                return;
            }
            if (row_ != s.row) row_ = s.row, note_.clear();
            if (!click) return;
            if (rows_[row_].change && x >= s.middle - (s.x + s.w - s.middle)) change(x < s.middle ? -1 : 1);
            else act();
            return;
        }
    }

    // --- the rows of each tab ---
    void fill() {
        rows_.clear();
        dirty_ = true;
        switch (tab_) {
        case kGame:
            add("Resume", "", "Back to the game.", [this] { hide(); });
            add("Restart the game", "", "Starts again from the title. What isn't saved in the game is lost.", [this] {
                host_->session_set(PSX_MENU_SESSION_RESTART_GAME, 1);
                host_->request_exit(PSX_MENU_EXIT_RELAUNCH);
            });
            add("Quit", "", "Closes the game. What isn't saved in the game is lost.", [this] { host_->request_exit(PSX_MENU_EXIT_QUIT); });
            break;
        case kDisplay:
            pick("Window", kWindow, options_.window, "How the game sits on the screen.", [this] { apply_video(); });
            if (options_.window == 0) {
                int w = 0, h = 0;
                SDL_GetWindowSize(window_, &w, &h);
                add("Window size", std::to_string(w) + " x " + std::to_string(h), "Dragging the window's edge works too.", nullptr, [this, h](int by) {
                    int at = 0;
                    for (int i = 0; i < static_cast<int>(std::size(kHeights)); ++i)
                        if (std::abs(kHeights[i] - h) < std::abs(kHeights[at] - h)) at = i;
                    window_height(kHeights[std::clamp(at + by, 0, static_cast<int>(std::size(kHeights)) - 1)]);
                });
            }
            pick("Resolution", kResolution, options_.resolution, "How finely the picture is drawn, whatever the window's size.", [this] { apply_video(); });
            pick("Stretch to 16:9", kOnOff, options_.stretch, "Fills a wide screen by widening the 4:3 picture. Off keeps the true shape.", [this] {
                apply_shape();
                int h = 0;
                SDL_GetWindowSize(window_, nullptr, &h);
                if (options_.window == 0) window_height(h);
            });
            pick("VSync", kVsync, options_.vsync, "On stops the picture from tearing.", [this] { apply_video(); });
            add("Reset display options", "", "Puts this page back to how it came.", [this] {
                const Options old = options_;
                options_ = Options{};
                options_.volume = old.volume, options_.pad_background = old.pad_background;
                apply_video(), apply_shape();
                window_height(720);
                write_options();
                note_ = "Display options reset.";
            });
            break;
        case kSound:
            add("Volume", std::to_string(options_.volume) + "%", "Music, voices and effects together.", nullptr, [this](int by) {
                options_.volume = std::clamp(options_.volume + by * 5, 0, 100);
                host_->session_set(PSX_MENU_SESSION_VOLUME, options_.volume);
                write_options();
            });
            rows_.back().level = options_.volume / 100.0f;
            break;
        case kKeyboard: {
            int now = -1;
            for (int l = 0; l < static_cast<int>(std::size(kLayouts)); ++l) {
                bool same = true;
                for (int i = 0; i < kButtonCount; ++i) same = same && psx_keybinds_get_button(1, kButtons[i].key) == kLayouts[l].key[i];
                if (same) now = l;
            }
            add("Layout", now < 0 ? "Your own" : kLayouts[now].name, "Ready-made keys. Change single keys below.", nullptr, [this, now](int by) {
                const int n = static_cast<int>(std::size(kLayouts)), l = now < 0 ? 0 : (now + by + n) % n;
                for (int i = 0; i < kButtonCount; ++i) bind(i, kLayouts[l].key[i]);
                psx_keybinds_save();
            });
            for (int i = 0; i < kButtonCount; ++i) {
                const char *k = SDL_GetScancodeName(psx_keybinds_get_button(1, kButtons[i].key));
                add(kButtons[i].name, capture_ == i ? "Press a key..." : k && *k ? k : "None", "Enter, then the new key. Escape cancels.", [this, i] { capture_ = i; });
            }
            break;
        }
        case kController:
            for (int i = 0; i < kButtonCount; ++i)
                add(kButtons[i].name, capture_ == i ? "Press a button..." : pad_name(pad_[i]), "Choose, then press the new button on the controller. Escape cancels.", [this, i] { capture_ = i; });
            pick("Works in the background", kOnOff, options_.pad_background, "On: the controller also plays while another window is in front.", [this] { apply_pad_background(); });
            add("Reset controller", "", "Puts every button back to its usual place.", [this] {
                for (int i = 0; i < kButtonCount; ++i) pad_[i] = kButtons[i].pad_default;
                write_pad();
                note_ = "Controller reset.";
            });
            break;
        case kSaves: {
            long long when = 0;
            const bool used = host_->state_info(slot_, &when);
            add("Quick save slot", std::to_string(slot_ + 1) + (used ? "  -  " + date(when) : "  -  empty"), "Quick saves are extra. They can stop working after an update, so save in the game too.", nullptr,
                [this](int by) { const int n = std::max(1, host_->state_slot_count()); slot_ = (slot_ + by + n) % n; });
            add("Save to this slot", "", used ? "Replaces what is in this slot." : "Keeps this exact moment.", [this] {
                host_->state_save(slot_) ? hide() : void(note_ = "The game can't be saved at this moment.");
            });
            add("Load this slot", "", used ? "Goes back to that moment. What came after it is lost." : "This slot is empty.", [this] {
                host_->state_load(slot_) ? hide() : void(note_ = "There is nothing to load in this slot.");
            });
            for (int c = 0; c < 2; ++c) {
                MemcardSummary s{};
                const bool there = memcard_is_present(c) && !card_path(c).empty() && memcard_summary_path(card_path(c).string().c_str(), &s) == 0 && s.valid;
                add("Memory card " + std::to_string(c + 1), there ? std::to_string(15 - s.used_blocks) + " of 15 blocks free" : "Not in use", "The game's own saves. Enter opens their folder.", [this] { open_folder(); });
            }
            add("Back up memory cards", "", "Puts copies of both cards in the folder \"backups\" beside them.", [this] { back_up(); });
            break;
        }
        default: break;
        }
        row_ = std::clamp(row_, 0, static_cast<int>(rows_.size()) - 1);
    }
    void add(const std::string &name, const std::string &value, const std::string &hint, std::function<void()> act, std::function<void(int)> change = nullptr) {
        rows_.push_back({name, value, hint, std::move(change), std::move(act)});
    }
    void pick(const char *name, std::span<const Choice> list, int &value, const char *hint, std::function<void()> then) {
        add(name, name_of(list, value), hint, nullptr, [this, list, &value, then = std::move(then)](int by) {
            value = step(list, value, by);
            then();
            write_options();
        });
    }
    static std::string date(long long t) {
        const std::time_t v = static_cast<std::time_t>(t);
        char s[32] = "";
        if (const std::tm *tm = std::localtime(&v)) std::strftime(s, sizeof s, "%Y-%m-%d %H:%M", tm);
        return s;
    }

    // --- keys and buttons ---
    static void bind(int i, SDL_Scancode k) {
        psx_keybinds_set_button(1, kButtons[i].key, k);
        psx_keybinds_set_button_alt(1, kButtons[i].key, SDL_SCANCODE_UNKNOWN);
    }
    int captured(const SDL_Event &e) {
        const int i = capture_;
        if (e.type == SDL_EVENT_KEY_DOWN) {
            if (e.key.repeat) return 1;
            capture_ = -1;
            const SDL_Scancode k = e.key.scancode;
            if (tab_ == kKeyboard && k != SDL_SCANCODE_ESCAPE && k != SDL_SCANCODE_F1) {
                const SDL_Scancode old = psx_keybinds_get_button(1, kButtons[i].key);
                for (int j = 0; j < kButtonCount; ++j)  // the two buttons change places, so none is left without a key
                    if (j != i && psx_keybinds_get_button(1, kButtons[j].key) == k) bind(j, old);
                bind(i, k);
                psx_keybinds_save();
            }
            return fill(), 1;
        }
        std::string name;
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            if (const char *n = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(e.gbutton.button))) name = n;
        } else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && e.gaxis.value > 20000) {
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) name = "lefttrigger";
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) name = "righttrigger";
        }
        if (!name.empty() && tab_ == kController) {
            for (int j = 0; j < kButtonCount; ++j)
                if (j != i && pad_[j] == name) pad_[j] = pad_[i];
            pad_[i] = name, capture_ = -1;
            write_pad();
            return fill(), 1;
        }
        return e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? capture_ = -1, fill(), 1 : e.type != SDL_EVENT_QUIT && !(e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST);
    }
    static std::string pad_name(const std::string &n) {
        static constexpr std::array<std::array<const char *, 2>, 16> names{{{"a", "A / Cross"}, {"b", "B / Circle"}, {"x", "X / Square"}, {"y", "Y / Triangle"}, {"leftshoulder", "L1 / LB"}, {"rightshoulder", "R1 / RB"},
            {"lefttrigger", "L2 / LT"}, {"righttrigger", "R2 / RT"}, {"leftstick", "Left stick press"}, {"rightstick", "Right stick press"}, {"dpup", "D-pad up"}, {"dpdown", "D-pad down"},
            {"dpleft", "D-pad left"}, {"dpright", "D-pad right"}, {"start", "Start"}, {"back", "Back / Select"}}};
        for (const auto &p : names)
            if (n == p[0]) return p[1];
        return n.empty() ? "None" : n;
    }
    // input.ini belongs to PSXRecomp: only the lines of [mapping] for these buttons are read and replaced.
    template <class F> static std::string each_mapping(F f) {
        std::ifstream in(program_folder() / "input.ini");
        std::string out, section;
        for (std::string l; std::getline(in, l); out += l + "\n") {
            if (!l.empty() && l[0] == '[') section = l.substr(0, l.find(']') + 1);
            const auto eq = l.find('=');
            if (section != "[mapping]" || eq == std::string::npos || l[0] == ';') continue;
            const auto trim = [](std::string s) { s.erase(0, s.find_first_not_of(" \t")); s.erase(s.find_last_not_of(" \t\r") + 1); return s; };
            for (int i = 0; i < kButtonCount; ++i)
                if (trim(l.substr(0, eq)) == kButtons[i].pad) f(i, trim(l.substr(eq + 1)), l);
        }
        return out;
    }
    void read_pad() {
        for (int i = 0; i < kButtonCount; ++i) pad_[i] = kButtons[i].pad_default;
        each_mapping([&](int i, const std::string &v, std::string &) { pad_[i] = v; });
    }
    void write_pad() {
        const std::string text = each_mapping([&](int i, const std::string &, std::string &line) { line = std::string(kButtons[i].pad) + " = " + pad_[i]; });
        if (text.empty()) return void(note_ = "The controller settings can't be saved.");
        std::ofstream(program_folder() / "input.ini", std::ios::trunc) << text;
        host_->reload_bindings();
    }

    // --- memory cards ---
    static fs::path card_path(int card) {
        const char *p = nullptr;
        memcard_debug_info(card, &p, nullptr, nullptr, nullptr);
        return p ? fs::path(p) : fs::path();
    }
    void open_folder() {
        const std::u8string folder = fs::absolute(card_path(0).parent_path()).generic_u8string();
        std::string url = "file://";
        if (!folder.empty() && folder[0] != '/') url += '/';
        for (const char8_t c : folder) {
            const auto b = static_cast<unsigned char>(c);
            char hex[4];
            if (std::isalnum(b) || b == '/' || b == '-' || b == '_' || b == '.' || b == ':') url += static_cast<char>(b);
            else std::snprintf(hex, sizeof hex, "%%%02X", b), url += hex;
        }
        note_ = SDL_OpenURL(url.c_str()) ? "The folder is open." : "The folder can't be opened.";
    }
    void back_up() {
        memcard_flush_all();
        char stamp[32] = "";
        const std::time_t now = std::time(nullptr);
        if (const std::tm *tm = std::localtime(&now)) std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H-%M-%S", tm);
        std::error_code ec;
        int copies = 0;
        for (int c = 0; c < 2; ++c) {
            const fs::path card = card_path(c), to = card.parent_path() / "backups" / stamp;
            if (card.empty() || !fs::exists(card, ec)) continue;
            fs::create_directories(to, ec);
            if (fs::copy_file(card, to / card.filename(), ec)) ++copies;
        }
        note_ = copies ? "Copied " + std::to_string(copies) + (copies == 1 ? " card." : " cards.") : "The cards can't be copied.";
    }

    // --- drawing ---
    struct Spot { float x, y, w, h; int tab, row; float middle; };

    void paint(int w, int h) {
        dirty_ = false;
        shown_w_ = w, shown_h_ = h, uploaded_ = false;
        spots_.clear();
        canvas_.begin(w, h);
        const float u = std::min(h / 720.0f, w / 960.0f);  // the smallest window is 4:3
        const float pw = 900 * u, ph = 620 * u, x = (w - pw) / 2, y = (h - ph) / 2, side = 200 * u;
        canvas_.box(0, 0, static_cast<float>(w), static_cast<float>(h), 0, {0, 0, 0, 120});
        canvas_.box(x, y, pw, ph, 14 * u, kBack);
        canvas_.box(x, y, side, ph, 14 * u, kSide);
        canvas_.text(x + 24 * u, y + 24 * u, 26 * u, "PC options", kText, Weight::bold);
        for (int t = 0; t < kTabs; ++t) {
            const float ty = y + (78 + t * 46) * u;
            if (t == tab_) canvas_.box(x + 12 * u, ty, side - 24 * u, 38 * u, 8 * u, kAccent);
            canvas_.text(x + 26 * u, ty + 8 * u, 21 * u, kTabNames[t], t == tab_ ? kDark : kSoft, t == tab_ ? Weight::bold : Weight::regular);
            spots_.push_back({x + 12 * u, ty, side - 24 * u, 38 * u, t, -1, 0});
        }
        canvas_.text(x + 24 * u, y + ph - 62 * u, 15 * u, "Q / E or L1 / R1: page", kSoft);
        canvas_.text(x + 24 * u, y + ph - 40 * u, 15 * u, "Escape: back to game", kSoft);

        const float rx = x + side + 20 * u, rw = pw - side - 40 * u, rh = 42 * u, hint = 56 * u;
        const bool picture = tab_ == kSaves;
        const int fit = std::max(1, static_cast<int>((ph - 24 * u - hint) / rh)), n = static_cast<int>(rows_.size());
        top_ = std::clamp(top_, std::max(0, row_ - fit + 1), row_);
        top_ = std::min(top_, std::max(0, n - fit));
        for (int i = top_; i < std::min(n, top_ + fit); ++i) {
            const Row &r = rows_[i];
            const float ry = y + 20 * u + (i - top_) * rh;
            const bool on = i == row_;
            if (on) canvas_.box(rx, ry, rw, rh - 4 * u, 8 * u, kRow), canvas_.box(rx, ry + 8 * u, 4 * u, rh - 20 * u, 2 * u, kAccent);
            canvas_.text(rx + 18 * u, ry + 8 * u, 21 * u, r.name, kText, on ? Weight::bold : Weight::regular);
            const float right = rx + rw - 18 * u, arrows = r.change ? 26 * u : 0, vw = canvas_.width(20 * u, r.value);
            const float middle = right - arrows - (r.level >= 0 ? 220 * u : vw) / 2;
            if (r.level >= 0) {
                const float bw = 150 * u, bx = right - arrows - 220 * u;
                canvas_.box(bx, ry + 15 * u, bw, 8 * u, 4 * u, kTrack);
                canvas_.box(bx, ry + 15 * u, std::max(8 * u, bw * r.level), 8 * u, 4 * u, kAccent);
            }
            canvas_.text(right - arrows - vw, ry + 9 * u, 20 * u, r.value, on ? kAccent : kSoft);
            if (r.change && on) {
                canvas_.text(right - 14 * u, ry + 7 * u, 22 * u, ">", kAccent, Weight::bold);
                canvas_.text(right - arrows - (r.level >= 0 ? 220 * u : vw) - 26 * u, ry + 7 * u, 22 * u, "<", kAccent, Weight::bold);
            }
            spots_.push_back({rx, ry, rw, rh - 4 * u, -1, i, middle});
        }
        if (picture && host_->state_info(slot_, nullptr)) {
            std::vector<unsigned> t(160 * 120);
            if (host_->state_thumb(slot_, t.data(), 160, 120)) canvas_.image(rx + rw - 216 * u, y + 20 * u + n * rh + 10 * u, 216 * u, 162 * u, t.data(), 160, 120);
        }
        if (n > fit) {
            const float th = fit * rh, bar = th * fit / n;
            canvas_.box(x + pw - 12 * u, y + 20 * u + (th - bar) * top_ / (n - fit), 4 * u, bar, 2 * u, kTrack);
        }
        canvas_.text(rx + 18 * u, y + ph - 40 * u, 17 * u, note_.empty() ? rows_[row_].hint : note_, note_.empty() ? kSoft : kAccent);
    }

    // --- OpenGL ---
    struct {
        PFNGLCREATESHADERPROC CreateShader; PFNGLSHADERSOURCEPROC ShaderSource; PFNGLCOMPILESHADERPROC CompileShader; PFNGLDELETESHADERPROC DeleteShader;
        PFNGLCREATEPROGRAMPROC CreateProgram; PFNGLATTACHSHADERPROC AttachShader; PFNGLLINKPROGRAMPROC LinkProgram; PFNGLGETPROGRAMIVPROC GetProgramiv;
        PFNGLDELETEPROGRAMPROC DeleteProgram; PFNGLUSEPROGRAMPROC UseProgram; PFNGLGENVERTEXARRAYSPROC GenVertexArrays; PFNGLBINDVERTEXARRAYPROC BindVertexArray;
        PFNGLDELETEVERTEXARRAYSPROC DeleteVertexArrays; PFNGLACTIVETEXTUREPROC ActiveTexture; PFNGLBLENDFUNCSEPARATEPROC BlendFuncSeparate;
        PFNGLBLENDEQUATIONSEPARATEPROC BlendEquationSeparate; PFNGLBINDBUFFERPROC BindBuffer; PFNGLBINDSAMPLERPROC BindSampler;
        PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation; PFNGLUNIFORM1IPROC Uniform1i;
    } gl{};
    bool load_gl() {
        bool ok = true;
        const auto get = [&](auto &f, const char *name) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(SDL_GL_GetProcAddress(name)); ok = ok && f; };
        get(gl.CreateShader, "glCreateShader"), get(gl.ShaderSource, "glShaderSource"), get(gl.CompileShader, "glCompileShader"), get(gl.DeleteShader, "glDeleteShader");
        get(gl.CreateProgram, "glCreateProgram"), get(gl.AttachShader, "glAttachShader"), get(gl.LinkProgram, "glLinkProgram"), get(gl.GetProgramiv, "glGetProgramiv");
        get(gl.DeleteProgram, "glDeleteProgram"), get(gl.UseProgram, "glUseProgram"), get(gl.GenVertexArrays, "glGenVertexArrays"), get(gl.BindVertexArray, "glBindVertexArray");
        get(gl.DeleteVertexArrays, "glDeleteVertexArrays"), get(gl.ActiveTexture, "glActiveTexture"), get(gl.BlendFuncSeparate, "glBlendFuncSeparate");
        get(gl.BlendEquationSeparate, "glBlendEquationSeparate"), get(gl.BindBuffer, "glBindBuffer"), get(gl.BindSampler, "glBindSampler");
        get(gl.GetUniformLocation, "glGetUniformLocation"), get(gl.Uniform1i, "glUniform1i");
        return ok;
    }
    bool make_program() {
        const char *vs = "#version 330 core\nout vec2 at;\nvoid main() { vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1); at = vec2(p.x, 1.0 - p.y); gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }\n";
        const char *fs_ = "#version 330 core\nin vec2 at;\nout vec4 color;\nuniform sampler2D picture;\nvoid main() { color = texture(picture, at); }\n";
        const GLuint v = gl.CreateShader(GL_VERTEX_SHADER), f = gl.CreateShader(GL_FRAGMENT_SHADER);
        gl.ShaderSource(v, 1, &vs, nullptr), gl.CompileShader(v);
        gl.ShaderSource(f, 1, &fs_, nullptr), gl.CompileShader(f);
        program_ = gl.CreateProgram();
        gl.AttachShader(program_, v), gl.AttachShader(program_, f), gl.LinkProgram(program_);
        gl.DeleteShader(v), gl.DeleteShader(f);
        GLint ok = 0;
        gl.GetProgramiv(program_, GL_LINK_STATUS, &ok);
        gl.GenVertexArrays(1, &array_);
        glGenTextures(1, &texture_);
        if (!ok) std::fprintf(stderr, "menu: the shader does not link\n");
        return ok != 0;
    }
    // The renderer must find OpenGL as it left it.
    void present(int w, int h) {
        GLint program, array, active, texture, sampler, unpack, align, row, skip_r, skip_p, src_c, dst_c, src_a, dst_a, eq_c, eq_a, view[4];
        GLboolean mask[4];
        glGetIntegerv(GL_CURRENT_PROGRAM, &program), glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &array), glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        gl.ActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture), glGetIntegerv(GL_SAMPLER_BINDING, &sampler), glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &align), glGetIntegerv(GL_UNPACK_ROW_LENGTH, &row), glGetIntegerv(GL_UNPACK_SKIP_ROWS, &skip_r), glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &skip_p);
        glGetIntegerv(GL_BLEND_SRC_RGB, &src_c), glGetIntegerv(GL_BLEND_DST_RGB, &dst_c), glGetIntegerv(GL_BLEND_SRC_ALPHA, &src_a), glGetIntegerv(GL_BLEND_DST_ALPHA, &dst_a);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &eq_c), glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &eq_a), glGetIntegerv(GL_VIEWPORT, view), glGetBooleanv(GL_COLOR_WRITEMASK, mask);
        constexpr GLenum caps[] = {GL_BLEND, GL_DEPTH_TEST, GL_SCISSOR_TEST, GL_STENCIL_TEST, GL_CULL_FACE, GL_FRAMEBUFFER_SRGB};
        GLboolean was[std::size(caps)];
        for (std::size_t i = 0; i < std::size(caps); ++i) was[i] = glIsEnabled(caps[i]), glDisable(caps[i]);

        if (program_ || make_program()) {
            glBindTexture(GL_TEXTURE_2D, texture_), gl.BindSampler(0, 0);
            if (!uploaded_) {
                gl.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 4), glPixelStorei(GL_UNPACK_ROW_LENGTH, 0), glPixelStorei(GL_UNPACK_SKIP_ROWS, 0), glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, canvas_.rgba.data());
                uploaded_ = true;
            }
            glEnable(GL_BLEND), glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE), glViewport(0, 0, w, h);
            gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD), gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE);
            gl.UseProgram(program_), gl.Uniform1i(gl.GetUniformLocation(program_, "picture"), 0), gl.BindVertexArray(array_);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }

        for (std::size_t i = 0; i < std::size(caps); ++i) was[i] ? glEnable(caps[i]) : glDisable(caps[i]);
        glColorMask(mask[0], mask[1], mask[2], mask[3]), glViewport(view[0], view[1], view[2], view[3]);
        gl.BlendEquationSeparate(eq_c, eq_a), gl.BlendFuncSeparate(src_c, dst_c, src_a, dst_a);
        glPixelStorei(GL_UNPACK_ALIGNMENT, align), glPixelStorei(GL_UNPACK_ROW_LENGTH, row), glPixelStorei(GL_UNPACK_SKIP_ROWS, skip_r), glPixelStorei(GL_UNPACK_SKIP_PIXELS, skip_p);
        gl.BindBuffer(GL_PIXEL_UNPACK_BUFFER, unpack), gl.BindSampler(0, sampler), glBindTexture(GL_TEXTURE_2D, texture);
        gl.ActiveTexture(active), gl.BindVertexArray(array), gl.UseProgram(program);
    }

    std::mutex lock_;
    SDL_Window *window_ = nullptr;
    const PsxMenuHost *host_ = nullptr;
    Options options_;
    std::array<std::string, kButtonCount> pad_;
    std::vector<SDL_JoystickID> pads_;
    bool open_ = false, leaving_ = false, dirty_ = true, uploaded_ = false, cursor_was_ = true;
    int tab_ = kGame, row_ = 0, top_ = 0, capture_ = -1, slot_ = 0, shown_w_ = 0, shown_h_ = 0;
    std::vector<Row> rows_;
    std::vector<Spot> spots_;
    std::string note_;
    Canvas canvas_;
    GLuint texture_ = 0, program_ = 0, array_ = 0;
};

Menu &the_menu() {
    static Menu m;
    return m;
}

const PsxMenuProvider kProvider = {
    PSX_MENU_ABI_VERSION, "Linda3 PC options", nullptr,
    [](void *, void *window, void *, const PsxMenuHost *host) { return the_menu().attach(static_cast<SDL_Window *>(window), host); },
    [](void *, const void *e) { return the_menu().event(*static_cast<const SDL_Event *>(e)); },
    [](void *) { return the_menu().is_open(); },
    [](void *, int open) { the_menu().set_open(open); },
    [](void *, int w, int h) { the_menu().draw(w, h); },
    [](void *) { the_menu().detach(); }};

const int registered = psx_menu_set_provider(&kProvider);

}  // namespace
}  // namespace menu
