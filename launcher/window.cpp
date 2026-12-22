#include "window.hpp"

#include "builder.hpp"
#include "canvas.hpp"
#include "disc.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

extern "C" {  // made from launcher/art by CMake
extern const unsigned char linda3_art_sky[], linda3_art_far[], linda3_art_near[], linda3_art_herd[], linda3_icon[];
extern const unsigned linda3_art_sky_size, linda3_art_far_size, linda3_art_near_size, linda3_art_herd_size, linda3_icon_size;
}

namespace linda3 {
namespace {

using menu::Canvas;
using menu::Color;
using menu::Weight;

constexpr Color kWhite{255, 250, 244}, kText{226, 216, 226}, kSoft{168, 152, 176}, kAccent{255, 170, 88}, kDark{30, 12, 28}, kGood{150, 224, 160}, kBad{255, 146, 126}, kCard{14, 9, 26, 226}, kField{255, 255, 255, 16},
    kFieldOn{255, 255, 255, 30}, kLine{255, 255, 255, 34};
constexpr const char *kFolderName = "Linda3 Again Recompiled", *kTitle = "Linda\xC2\xB3 Again";
constexpr float kHigh = 720, kFileRow = 42;  // everything is laid out in a window 720 high
constexpr int kFileRows = 10;

enum Item { kDisc, kFolder, kPlay, kQuit, kItems, kCancel };
enum class Screen { home, files, building };

struct File {
    std::string name;
    fs::path path;
    enum Kind { use_folder, up, folder, disc } kind;
};

struct Answer {  // of the system's file dialog; it comes from another thread
    std::mutex lock;
    bool done = false, available = true;
    std::string path;
};

std::string lower(std::string s) {
    for (char &c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return s;
}

class Window {
public:
    explicit Window(Setup &s) : s_(s) {}
    ~Window() {
        if (worker_.joinable()) progress_->cancel = true, worker_.join();
        for (SDL_Gamepad *p : pads_) SDL_CloseGamepad(p);
        for (SDL_Texture *t : {sky_, far_, near_, herd_, ui_}) SDL_DestroyTexture(t);
        SDL_DestroyRenderer(renderer_);
        SDL_DestroyWindow(window_);
    }

    SetupResult run(bool hidden) {
        int w = 1280, h = 720;
        if (const SDL_DisplayMode *m = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay())) h = std::clamp(m->h * 2 / 3, 480, 1440), w = std::min(h * 16 / 9, m->w);
        window_ = SDL_CreateWindow("Linda3 Again Recompiled", w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (hidden ? SDL_WINDOW_HIDDEN : 0));
        if (window_) renderer_ = SDL_CreateRenderer(window_, nullptr);
        if (window_ && !renderer_) renderer_ = SDL_CreateRenderer(window_, SDL_SOFTWARE_RENDERER);
        if (!renderer_) return SetupResult::no_window;
        SDL_SetRenderVSync(renderer_, 1);
        moving_ = std::string(SDL_GetRendererName(renderer_)) != SDL_SOFTWARE_RENDERER;
        SDL_SetWindowMinimumSize(window_, 800, 480);
        if (SDL_Surface *icon = picture(linda3_icon, linda3_icon_size)) SDL_SetWindowIcon(window_, icon), SDL_DestroySurface(icon);
        sky_ = texture(linda3_art_sky, linda3_art_sky_size), far_ = texture(linda3_art_far, linda3_art_far_size);
        near_ = texture(linda3_art_near, linda3_art_near_size), herd_ = texture(linda3_art_herd, linda3_art_herd_size);

        look_at_disc();
        look_at_folder();
        selected_ = disc_ok_ ? kPlay : kDisc;
        if (!s_.message.empty()) say(s_.message, true);
        if (s_.build_and_play) start_building();
        script_ = env("LINDA3_SETUP_KEYS");
        while (!result_) {
            const bool shown = !(SDL_GetWindowFlags(window_) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED | SDL_WINDOW_HIDDEN)), active = SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS;
            SDL_Event e;
            if (SDL_WaitEventTimeout(&e, moving_ && shown && active ? 1 : 80)) do handle(e);
                while (!result_ && SDL_PollEvent(&e));
            run_script();
            check_dialog();
            check_building();
            hold_direction();
            if (result_) break;
            if (dirty_ || (moving_ && shown) || (screen_ == Screen::building && shown)) draw();
        }
        return *result_;
    }

private:
    static SDL_Surface *picture(const unsigned char *data, unsigned size) { return SDL_LoadPNG_IO(SDL_IOFromConstMem(data, size), true); }
    SDL_Texture *texture(const unsigned char *data, unsigned size) {
        SDL_Surface *s = picture(data, size);
        SDL_Texture *t = s ? SDL_CreateTextureFromSurface(renderer_, s) : nullptr;
        SDL_DestroySurface(s);
        return t;
    }

    // --- what is chosen ---

    void say(const std::string &text, bool error) { message_ = text, message_is_error_ = error, dirty_ = true; }

    void look_at_disc() {
        disc_problem_.clear();
        DiscFiles files;
        disc_ok_ = !s_.disc.empty() && read_disc(s_.disc, files, disc_problem_) == DiscState::ok;
        if (!s_.disc.empty() && !disc_ok_) say(disc_problem_, true);
    }
    void look_at_folder() { built_ = !s_.folder.empty() && Builder(path(s_.program_dir), path(s_.folder)).up_to_date(); }

    void choose_disc(const std::string &file) {
        s_.disc = file;
        say("", false);
        look_at_disc();
        selected_ = disc_ok_ ? kPlay : kDisc;
    }
    void choose_folder(const std::string &folder) {
        fs::path p = path(folder);
        std::error_code ec;
        // A folder with other things in it gets a folder of the game's own.
        if (fs::is_directory(p, ec) && !fs::is_empty(p, ec) && !fs::exists(p / "game", ec) && !fs::exists(p / "options.ini", ec)) p /= kFolderName;
        s_.folder = utf8(p);
        look_at_folder();
        say("", false);
        selected_ = disc_ok_ ? kPlay : kDisc;
    }

    fs::path start_folder(bool folder) const {
        std::error_code ec;
        fs::path p = folder ? path(s_.folder) : path(s_.disc).parent_path();
        while (!p.empty() && !fs::is_directory(p, ec) && p != p.parent_path()) p = p.parent_path();
        if (!p.empty() && fs::is_directory(p, ec)) return p;
        const std::string home = env(
#ifdef _WIN32
            "USERPROFILE");
        return home.empty() ? "C:\\" : path(home);
#else
            "HOME");
        return home.empty() ? "/" : path(home);
#endif
    }

    void ask(bool folder) {
        asking_folder_ = folder;
        say("", false);
        if (pad_ || env("XDG_CURRENT_DESKTOP") == "gamescope" || !env("LINDA3_SETUP_KEYS").empty()) return browse(start_folder(folder));  // no mouse at hand: the list in this window
        answer_ = std::make_shared<Answer>();
        auto *keep = new std::shared_ptr<Answer>(answer_);
        const auto done = [](void *user, const char *const *files, int) {
            const std::unique_ptr<std::shared_ptr<Answer>> a(static_cast<std::shared_ptr<Answer> *>(user));
            std::lock_guard l((*a)->lock);
            (*a)->available = files != nullptr;
            if (files && *files) (*a)->path = *files;
            (*a)->done = true;
        };
        static constexpr SDL_DialogFileFilter kinds[] = {{"Disc images", "cue;bin;CUE;BIN"}, {"All files", "*"}};
        const std::string start = utf8(start_folder(folder));
        if (folder) SDL_ShowOpenFolderDialog(done, keep, window_, start.c_str(), false);
        else SDL_ShowOpenFileDialog(done, keep, window_, kinds, 2, start.c_str(), false);
    }
    void check_dialog() {
        if (!answer_) return;
        std::string file;
        {
            std::lock_guard l(answer_->lock);
            if (!answer_->done) return;
            if (!answer_->available) return answer_.reset(), browse(start_folder(asking_folder_));
            file = answer_->path;
        }
        answer_.reset();
        dirty_ = true;
        SDL_RaiseWindow(window_);
        if (!file.empty()) asking_folder_ ? choose_folder(file) : choose_disc(file);
    }

    void browse(const fs::path &where) {
        std::error_code ec;
        std::vector<File> list;
        fs::directory_iterator it(where, fs::directory_options::skip_permission_denied, ec);
        if (ec) return say("That folder can't be opened.", true);
        for (const fs::directory_iterator end; !ec && it != end; it.increment(ec)) {
            const std::string name = utf8(it->path().filename()), last = name.size() > 4 ? lower(name.substr(name.size() - 4)) : "";
            std::error_code e2;
            if (name.empty() || name[0] == '.' || name[0] == '$') continue;
            if (it->is_directory(e2)) list.push_back({name, it->path(), File::folder});
            else if (!asking_folder_ && (last == ".cue" || last == ".bin")) list.push_back({name, it->path(), File::disc});
        }
        std::sort(list.begin(), list.end(), [](const File &a, const File &b) { return a.kind != b.kind ? a.kind > b.kind : lower(a.name) < lower(b.name); });
        std::vector<File> head;
        if (asking_folder_) head.push_back({"Use this folder", where, File::use_folder});
        if (where.has_parent_path() && where != where.parent_path()) head.push_back({"Up one folder", where.parent_path(), File::up});
#ifdef _WIN32
        else
            for (char c = 'A'; c <= 'Z'; ++c)
                if (const fs::path drive = std::string(1, c) + ":\\"; drive != where && fs::exists(drive, ec)) head.push_back({std::string(1, c) + ":", drive, File::folder});
#endif
        const std::size_t first = head.size();
        list.insert(list.begin(), head.begin(), head.end());
        files_ = std::move(list), where_ = where;
        file_ = static_cast<int>(asking_folder_ || files_.size() <= first ? 0 : first);
        top_ = 0;
        screen_ = Screen::files, dirty_ = true;
    }

    void start_building() {
        message_.clear();
        progress_ = std::make_unique<BuildProgress>();
        progress_->say("Starting");
        screen_ = Screen::building, dirty_ = true;
        shown_ = 0;
        began_ = std::chrono::steady_clock::now();
        std::error_code ec;
        fs::create_directories(path(s_.folder), ec);
        worker_ = std::thread([b = Builder(path(s_.program_dir), path(s_.folder)), disc = s_.disc, p = progress_.get()] { b.build(disc, *p); });
    }
    void check_building() {
        if (screen_ != Screen::building || !progress_->finished) return;
        worker_.join();
        const std::string error = progress_->error;
        screen_ = Screen::home, dirty_ = true;
        look_at_folder();
        selected_ = kPlay;
        if (error.empty() && s_.build_and_play) result_ = SetupResult::play;
        else if (error.empty()) say("Your game is ready.", false);
        else if (s_.build_and_play && progress_->cancel) result_ = SetupResult::quit;
        else say(error, !progress_->cancel);
        s_.build_and_play = false;
        if (!(SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS)) SDL_FlashWindow(window_, SDL_FLASH_UNTIL_FOCUSED);
    }

    // --- input ---

    void move(int step) {
        dirty_ = true;
        if (screen_ == Screen::home) selected_ = (selected_ + step + kItems) % kItems;
        if (screen_ == Screen::files) {
            const int n = static_cast<int>(files_.size());
            file_ = std::abs(step) == 1 ? (file_ + step + n) % n : std::clamp(file_ + step, 0, n - 1);
            top_ = std::clamp(top_, file_ - kFileRows + 1, file_);
        }
    }
    void choose() {
        dirty_ = true;
        if (answer_) return;
        if (screen_ == Screen::files) {
            const File f = files_[static_cast<std::size_t>(file_)];
            if (f.kind == File::up || f.kind == File::folder) return browse(f.path);
            screen_ = Screen::home;
            f.kind == File::disc ? choose_disc(utf8(f.path)) : choose_folder(utf8(f.path));
            return;
        }
        if (screen_ != Screen::home) return;
        switch (selected_) {
        case kDisc: ask(false); break;
        case kFolder: ask(true); break;
        case kPlay:
            if (!disc_ok_) ask(false);
            else if (built_) result_ = SetupResult::play;
            else start_building();
            break;
        default: result_ = SetupResult::quit;
        }
    }
    void back() {
        dirty_ = true;
        if (screen_ == Screen::building) progress_->cancel = true;
        else if (screen_ == Screen::files) screen_ = Screen::home;
        else if (selected_ == kQuit) result_ = SetupResult::quit;
        else selected_ = kQuit;
    }
    void key(SDL_Keycode k) {
        switch (k) {
        case SDLK_UP: case SDLK_W: move(-1); break;
        case SDLK_DOWN: case SDLK_S: case SDLK_TAB: move(k == SDLK_TAB && SDL_GetModState() & SDL_KMOD_SHIFT ? -1 : 1); break;
        case SDLK_PAGEUP: move(-kFileRows); break;
        case SDLK_PAGEDOWN: move(kFileRows); break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: choose(); break;
        case SDLK_ESCAPE: case SDLK_BACKSPACE: back(); break;
        default: break;
        }
    }

    void handle(const SDL_Event &e) {
        switch (e.type) {
        case SDL_EVENT_QUIT:
            if (progress_) progress_->cancel = true;
            result_ = SetupResult::quit;
            break;
        case SDL_EVENT_KEY_DOWN:
            pad_ = false;
            if (e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && e.key.mod & SDL_KMOD_ALT)) SDL_SetWindowFullscreen(window_, !(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN));
            else if (!e.key.repeat || (e.key.key != SDLK_RETURN && e.key.key != SDLK_SPACE && e.key.key != SDLK_ESCAPE)) key(e.key.key);
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            if (SDL_Gamepad *p = SDL_OpenGamepad(e.gdevice.which)) pads_.push_back(p);
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
            const SDL_GamepadType t = SDL_GetGamepadTypeForID(e.gbutton.which);
            pad_ = true, sony_ = t == SDL_GAMEPAD_TYPE_PS3 || t == SDL_GAMEPAD_TYPE_PS4 || t == SDL_GAMEPAD_TYPE_PS5;
            dirty_ = true;
            if (e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP) move(-1);
            if (e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN) move(1);
            if (e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH || e.gbutton.button == SDL_GAMEPAD_BUTTON_START) choose();
            if (e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) back();
            break;
        }
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (e.gaxis.axis != SDL_GAMEPAD_AXIS_LEFTY) break;
            if (const int d = e.gaxis.value > 18000 ? 1 : e.gaxis.value < -18000 ? -1 : 0; d != stick_) {
                stick_ = d, stick_next_ = SDL_GetTicks() + 400;
                if (d) pad_ = true, move(d);
            }
            break;
        case SDL_EVENT_MOUSE_MOTION: point(e.motion.x, e.motion.y, false); break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.button == SDL_BUTTON_LEFT) pad_ = false, point(e.button.x, e.button.y, true);
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (screen_ == Screen::files) top_ = std::clamp(top_ - static_cast<int>(3 * e.wheel.y), 0, std::max(0, static_cast<int>(files_.size()) - kFileRows)), dirty_ = true;
            break;
        case SDL_EVENT_DROP_FILE: {
            std::error_code ec;
            if (screen_ == Screen::building || !e.drop.data) break;
            screen_ = Screen::home;
            fs::is_directory(path(e.drop.data), ec) ? choose_folder(e.drop.data) : choose_disc(e.drop.data);
            break;
        }
        default:
            if (e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST) dirty_ = true;
        }
    }
    void hold_direction() {
        if (stick_ && SDL_GetTicks() >= stick_next_) move(stick_), stick_next_ = SDL_GetTicks() + 120;
    }
    void point(float px, float py, bool click) {
        int ww = 1, wh = 1;
        SDL_GetWindowSize(window_, &ww, &wh);
        const float x = px * kHigh / static_cast<float>(wh), y = py * kHigh / static_cast<float>(wh);
        mouse_x_ = std::clamp(px / static_cast<float>(ww) - 0.5f, -0.5f, 0.5f);
        for (const Spot &s : spots_) {
            if (x < s.x || x >= s.x + s.w || y < s.y || y >= s.y + s.h) continue;
            if (s.index == kCancel && screen_ != Screen::files) return click ? back() : void();
            int &at = screen_ == Screen::files ? file_ : selected_;
            if (at != s.index) at = s.index, dirty_ = true;
            return click ? choose() : void();
        }
    }

    // For tests: LINDA3_SETUP_KEYS="down enter built shot:/a/file.png esc" does one thing every 0.3 seconds.
    void run_script() {
        if (script_.empty() || SDL_GetTicks() < script_next_) return;
        script_next_ = SDL_GetTicks() + 300;
        const std::size_t end = std::min(script_.find(' '), script_.size());
        const std::string word = script_.substr(0, end);
        script_.erase(0, end + 1);
        if (word == "down") key(SDLK_DOWN);
        if (word == "up") key(SDLK_UP);
        if (word == "enter") key(SDLK_RETURN);
        if (word == "esc") key(SDLK_ESCAPE);
        if (word == "pad") pad_ = dirty_ = true;
        if (word == "built" && screen_ == Screen::building) script_ = "built " + script_;  // waits for the end of the building
        if (word.starts_with("shot:")) {
            int w = 0, h = 0;
            SDL_GetRenderOutputSize(renderer_, &w, &h);
            SDL_Texture *t = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, w, h);
            SDL_SetRenderTarget(renderer_, t);
            dirty_ = true;
            draw(true);
            if (SDL_Surface *s = SDL_RenderReadPixels(renderer_, nullptr)) SDL_SavePNG(s, word.c_str() + 5), SDL_DestroySurface(s);
            SDL_SetRenderTarget(renderer_, nullptr);
            SDL_DestroyTexture(t);
        }
    }

    // --- drawing: `u_` pixels to a unit ---

    struct Spot { int index; float x, y, w, h; };

    void box(float x, float y, float w, float h, float r, Color c) { c_.box(x * u_, y * u_, w * u_, h * u_, r * u_, c); }
    void frame(float x, float y, float w, float h, float r, float line, Color c) { c_.frame(x * u_, y * u_, w * u_, h * u_, r * u_, line * u_, c); }
    float text(float x, float y, float size, const std::string &s, Color c, Weight w = Weight::regular, float spacing = 0) { return c_.text(x * u_, y * u_, size * u_, s, c, w, spacing * u_) / u_; }
    float width(float size, const std::string &s, Weight w = Weight::regular) { return c_.width(size * u_, s, w) / u_; }

    // The middle of a long path is left out.
    std::string fitted(const std::string &s, float size, float room) {
        if (width(size, s) <= room) return s;
        std::vector<std::string> letters;
        for (std::size_t i = 0; i < s.size();) {
            const unsigned char b = static_cast<unsigned char>(s[i]);
            const std::size_t n = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
            letters.push_back(s.substr(i, n)), i += n;
        }
        std::string head, tail;
        for (std::size_t a = 0, b = letters.size(); a < b;) {
            if (width(size, head + letters[a] + "..." + tail) > room) break;
            head += letters[a++];
            for (int k = 0; k < 2 && a < b; ++k) {  // more of the end, which tells the files apart
                if (width(size, head + "..." + letters[b - 1] + tail) > room) break;
                tail = letters[--b] + tail;
            }
        }
        return head + "..." + tail;
    }
    float paragraph(float x, float y, float size, float room, const std::string &s, Color c) {
        std::string line;
        for (std::size_t i = 0; i < s.size();) {
            const std::size_t end = std::min(s.find(' ', i), s.size());
            std::string word = s.substr(i, end - i);
            if (width(size, word) > room) word = fitted(word, size, room);
            if (!line.empty() && width(size, line + " " + word) > room) text(x, y, size, line, c), y += size * 1.4f, line.clear();
            line += (line.empty() ? "" : " ") + word;
            i = end + 1;
        }
        if (!line.empty()) text(x, y, size, line, c), y += size * 1.4f;
        return y;
    }
    float hint(float right, float y, const char *key_name, const char *button, const char *what) {
        const std::string k = pad_ ? button : key_name;
        const float ww = width(13, what), kw = width(12, k, Weight::bold) + 14;
        text(right - ww, y, 13, what, kSoft);
        frame(right - ww - 8 - kw, y - 3, kw, 21, 5, 1, kLine);
        text(right - ww - 8 - kw + 7, y + 1, 12, k, kText, Weight::bold);
        return right - ww - kw - 26;
    }
    const char *yes() const { return sony_ ? "Cross" : "A"; }
    const char *no() const { return sony_ ? "Circle" : "B"; }

    void draw_home() {
        const float x = 72, w = 420;
        box(36, 36, w + 72, 648, 22, kCard);
        text(x - 2, 62, 58, kTitle, kWhite, Weight::bold);
        text(x, 132, 14, "RECOMPILED FOR PC", kAccent, Weight::bold, 3.2f);
        const auto field = [&](int item, float y, const char *name, const std::string &value, const char *state, Color color) {
            const bool on = selected_ == item;
            box(x, y, w, 80, 12, on ? kFieldOn : kField);
            if (on) frame(x, y, w, 80, 12, 2, kAccent);
            text(x + 18, y + 14, 14, name, kSoft, Weight::bold);
            const float sw = width(13, state, Weight::bold);
            box(x + w - 18 - sw - 18, y + 11, sw + 18, 22, 11, {color.r, color.g, color.b, 34});
            text(x + w - 18 - sw - 9, y + 14, 13, state, color, Weight::bold);
            text(x + 18, y + 42, 18, fitted(value, 18, w - 36), value.empty() ? kSoft : kWhite);
            spots_.push_back({item, x, y, w, 80});
        };
        field(kDisc, 176, "Disc image", s_.disc.empty() ? "Choose the .cue or .bin" : s_.disc, s_.disc.empty() ? "Needed" : disc_ok_ ? "Right disc" : "Not usable", s_.disc.empty() ? kAccent : disc_ok_ ? kGood : kBad);
        field(kFolder, 268, "Game folder", s_.folder, built_ ? "Built" : "Not built yet", built_ ? kGood : kSoft);
        const bool on = selected_ == kPlay, ready = disc_ok_;
        box(x, 366, w, 66, 14, ready ? kAccent : Color{255, 170, 88, 60});
        if (on) frame(x - 4, 362, w + 8, 74, 17, 2, kWhite);
        const char *play = built_ && ready ? "Play" : "Build the game";
        text(x + (w - width(25, play, Weight::bold)) / 2, 385, 25, play, ready ? kDark : kText, Weight::bold);
        spots_.push_back({kPlay, x, 366, w, 66});
        if (selected_ == kQuit) box(x, 446, w, 42, 12, kFieldOn), frame(x, 446, w, 42, 12, 2, kAccent);
        text(x + (w - width(17, "Quit")) / 2, 456, 17, "Quit", selected_ == kQuit ? kWhite : kSoft);
        spots_.push_back({kQuit, x, 446, w, 42});

        std::string about = selected_ == kDisc ? "The image you made of your own disc, with the English translation on it. You can also drop it on this window."
            : selected_ == kFolder             ? "The game is built here (10 MB). Your saves and settings are kept here, too."
            : selected_ == kQuit               ? "Close this window."
            : !disc_ok_                        ? "Choose your disc image first."
            : built_                           ? "Everything else is in the game: press Escape (or L3 + R3) for the PC options."
                                               : "Turns the code on your disc into a program for this PC. This happens once.";
        if (answer_) about = "Choose in the window that opened.";
        float y = 506;
        if (!message_.empty()) y = paragraph(x, y, 16, w, message_, message_is_error_ ? kBad : kGood) + 4;
        if (message_.empty() || !message_is_error_) paragraph(x, y, 15, w, about, kText);
        box(x, 602, w, 1, 0, kLine);
        text(x, 614, 13, "Disc needed", kAccent, Weight::bold);
        text(x + 92, 614, 13, "Linda\xC2\xB3 Again, SCPS-10039", kText);
        text(x + 92, 632, 13, "with the English translation v0.95.9", kText);
        text(x, 656, 12, "Version " LINDA3_VERSION, kSoft);
        hint(hint(x + w, 655, "Esc", no(), "Quit"), 655, "Enter", yes(), "Choose");
    }

    void draw_files() {
        const float x = 72, w = std::min(wide_ - 144, 860.0f);
        box(36, 36, w + 72, 648, 22, {14, 9, 26, 244});
        text(x, 58, 30, asking_folder_ ? "Game folder" : "Disc image", kWhite, Weight::bold);
        text(x, 98, 15, fitted(utf8(where_), 15, w), kAccent);
        for (int i = top_; i < std::min(top_ + kFileRows, static_cast<int>(files_.size())); ++i) {
            const File &f = files_[static_cast<std::size_t>(i)];
            const float y = 134 + static_cast<float>(i - top_) * (kFileRow + 6);
            if (i == file_) box(x - 14, y, w + 28, kFileRow, 9, kFieldOn), frame(x - 14, y, w + 28, kFileRow, 9, 2, kAccent);
            text(x, y + 10, 18, fitted(f.name, 18, w - 80), i == file_ ? kWhite : kText, f.kind == File::use_folder ? Weight::bold : Weight::regular);
            if (f.kind == File::folder) text(x + w - 40, y + 13, 13, "folder", kSoft);
            spots_.push_back({i, x - 14, y, w + 28, kFileRow});
        }
        if (const int n = static_cast<int>(files_.size()); n > kFileRows) {
            const float all = 474, bar = all * kFileRows / static_cast<float>(n);
            box(x + w + 22, 134 + (all - bar) * static_cast<float>(top_) / static_cast<float>(n - kFileRows), 4, bar, 2, kSoft);
        }
        if (!asking_folder_ && std::none_of(files_.begin(), files_.end(), [](const File &f) { return f.kind == File::disc; })) text(x, 630, 14, "No disc images (.cue, .bin) in this folder.", kSoft);
        if (!message_.empty()) text(x, 630, 14, message_, kBad);
        hint(hint(x + w, 655, "Esc", no(), "Back"), 655, "Enter", yes(), "Choose");
    }

    void draw_building() {
        const int s = static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - began_).count());
        const float x = 72, done = std::clamp(progress_->fraction.load(), 0.0f, 1.0f);
        box(36, 36, 492, 236, 22, kCard);
        text(x, 62, 34, "Building your game", kWhite, Weight::bold);
        char line[96];
        std::snprintf(line, sizeof line, "%d%%", static_cast<int>(done * 100));
        text(x, 114, 18, progress_->cancel ? "Stopping" : progress_->text(), kAccent, Weight::bold);
        text(x + 420 - width(18, line, Weight::bold), 114, 18, line, kAccent, Weight::bold);
        paragraph(x, 150, 15, 420, "The code on your disc is turned into a program for this PC. This happens once and takes about a minute.", kText);
        std::snprintf(line, sizeof line, "%d:%02d", s / 60, s % 60);
        text(x, 228, 13, line, kSoft);
        hint(x + 420, 228, "Esc", no(), "Cancel");
        spots_.push_back({kCancel, x + 330, 218, 100, 34});
    }

    void draw(bool shot = false) {
        int w = 0, h = 0;
        if (shot) SDL_GetCurrentRenderOutputSize(renderer_, &w, &h);
        else SDL_GetRenderOutputSize(renderer_, &w, &h);
        if (w < 16 || h < 16) return;
        const Uint64 now = SDL_GetTicks();
        if (screen_ == Screen::building && now - painted_ > 120) dirty_ = true;
        if (dirty_ || !ui_ || w != c_.w || h != c_.h) {
            dirty_ = false, painted_ = now;
            if (!ui_ || w != c_.w || h != c_.h) {
                SDL_DestroyTexture(ui_);
                ui_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, w, h);
                SDL_SetTextureBlendMode(ui_, SDL_BLENDMODE_BLEND);
            }
            c_.begin(w, h);
            u_ = static_cast<float>(h) / kHigh, wide_ = static_cast<float>(w) / u_;
            spots_.clear();
            screen_ == Screen::home ? draw_home() : screen_ == Screen::files ? draw_files() : draw_building();
            SDL_UpdateTexture(ui_, nullptr, c_.rgba.data(), w * 4);
        }
        // The scene fills the window; its parts slide a little against each other.
        const float fw = static_cast<float>(w), fh = static_cast<float>(h);
        slide_ += (mouse_x_ - slide_) * 0.05f;
        const float drift = moving_ ? std::sin(static_cast<float>(now) / 9000.0f) * 0.25f + slide_ : 0;
        SDL_SetRenderDrawColor(renderer_, 27, 13, 34, 255);
        SDL_RenderClear(renderer_);
        const float scale = std::max(fw / 1280, fh / 720) * 1.05f, sw = 1280 * scale, sh = 720 * scale;
        const auto layer = [&](SDL_Texture *t, float by) {
            const SDL_FRect to{std::clamp(fw - sw + (sw - fw) / 2 - drift * by * u_, fw - sw, 0.0f), fh - sh, sw, sh};  // a narrow window loses the left
            SDL_RenderTexture(renderer_, t, nullptr, &to);
        };
        layer(sky_, 6), layer(far_, 20), layer(near_, 46);
        if (screen_ == Screen::building && herd_) {  // the animals light up in pairs as it goes on
            float tw = 1, th = 1;
            SDL_GetTextureSize(herd_, &tw, &th);
            shown_ += (std::clamp(progress_->fraction.load(), 0.0f, 1.0f) - shown_) * (moving_ && !shot ? 0.08f : 1);
            const float room = std::min(fw - 96 * u_, 1200 * u_), high = room * th / tw, left = (fw - room) / 2, top = fh - high - 26 * u_;
            const SDL_FRect all{left, top, room, high}, from{0, 0, tw * shown_, th}, lit{left, top, room * shown_, high};
            SDL_SetTextureColorMod(herd_, 104, 62, 96), SDL_RenderTexture(renderer_, herd_, nullptr, &all);
            SDL_SetTextureColorMod(herd_, 255, 176, 96), SDL_RenderTexture(renderer_, herd_, &from, &lit);
        }
        SDL_RenderTexture(renderer_, ui_, nullptr, nullptr);
        if (!shot) SDL_RenderPresent(renderer_);
    }

    Setup &s_;
    SDL_Window *window_ = nullptr;
    SDL_Renderer *renderer_ = nullptr;
    SDL_Texture *sky_ = nullptr, *far_ = nullptr, *near_ = nullptr, *herd_ = nullptr, *ui_ = nullptr;
    Canvas c_;
    float u_ = 1, wide_ = 1280, mouse_x_ = 0, slide_ = 0, shown_ = 0;
    std::vector<Spot> spots_;
    std::vector<SDL_Gamepad *> pads_;
    bool pad_ = false, sony_ = false, moving_ = true, dirty_ = true, disc_ok_ = false, built_ = false, message_is_error_ = false, asking_folder_ = false;
    Screen screen_ = Screen::home;
    std::optional<SetupResult> result_;
    std::string message_, disc_problem_, script_;
    Uint64 script_next_ = 500, stick_next_ = 0, painted_ = 0;
    int stick_ = 0, selected_ = kPlay, file_ = 0, top_ = 0;
    std::vector<File> files_;
    fs::path where_;
    std::shared_ptr<Answer> answer_;
    std::unique_ptr<BuildProgress> progress_;
    std::thread worker_;
    std::chrono::steady_clock::time_point began_;
};

}  // namespace

SetupResult run_setup(Setup &setup) {
    SDL_SetHint(SDL_HINT_APP_NAME, "Linda3 Again Recompiled");
    SDL_SetHint(SDL_HINT_APP_ID, "linda3recomp");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "[setup] no window: %s\n", SDL_GetError());
        return SetupResult::no_window;
    }
    const SetupResult result = Window(setup).run(setup.hidden);
    SDL_Quit();
    return result;
}

}  // namespace linda3
