// The shipped program: it has no game code in it. The first start asks for the disc image and a folder and builds the game there
// (builder.cpp); then the game's code is loaded from that folder and PSXRecomp's own main goes on with it.
//
//   --data <folder>   the game folder (built code, saves, options) instead of the one chosen last
//   --rom <cue|bin>   the disc image instead of the one chosen last
//   --no-launcher     no first screen: builds if that is needed, then starts the game
//   --prepare         only builds, without a window: RecompLauncher's setup step. Prints "progress <0 to 1> <what>"
//   --version, --help
// Everything else goes to PSXRecomp. Exit codes: 2 the disc image can't be read, 3 another game, 4 cancelled, 5 no game code.
#include "builder.hpp"
#include "disc.hpp"
#include "game_link.h"
#include "window.hpp"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <io.h>
#include <shellapi.h>
#else
#include <unistd.h>
#endif

namespace linda3 {
namespace {

std::atomic<bool> g_stop{false};

fs::path program_file() {
#ifdef _WIN32
    std::wstring name(32768, L'\0');
    name.resize(GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size())));
    return name;
#else
    std::error_code ec;
    return fs::read_symlink("/proc/self/exe", ec);
#endif
}

// <variable>, else <home>/<below>
fs::path user_folder(const char *variable, const char *below) {
    if (const std::string v = env(variable); !v.empty()) return path(v);
    return path(env("HOME")) / below;
}
#ifdef _WIN32
constexpr const char *kFolderName = "Linda3 Again Recompiled";
fs::path choices_file() { return user_folder("APPDATA", "") / kFolderName / "launcher.ini"; }
fs::path default_folder() { return user_folder("LOCALAPPDATA", "") / kFolderName; }
#else
fs::path choices_file() { return user_folder("XDG_CONFIG_HOME", ".config") / "linda3recomp" / "launcher.ini"; }
fs::path default_folder() { return user_folder("XDG_DATA_HOME", ".local/share") / "linda3recomp"; }
#endif

void read_choices(Setup &s) {
    std::ifstream f(choices_file(), std::ios::binary);
    for (std::string l; std::getline(f, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.starts_with("disc=")) s.disc = l.substr(5);
        if (l.starts_with("folder=")) s.folder = l.substr(7);
    }
}
void write_choices(const Setup &s) {
    std::error_code ec;
    fs::create_directories(choices_file().parent_path(), ec);
    std::ofstream(choices_file(), std::ios::binary | std::ios::trunc) << "disc=" << s.disc << "\nfolder=" << s.folder << "\n";
}

std::string absolute(const std::string &p) {
    std::error_code ec;
    const fs::path a = fs::absolute(path(p), ec);
    return p.empty() || ec ? p : utf8(a.lexically_normal());
}

void print(const std::string &line) {
    std::fputs((line + "\n").c_str(), stdout);
    std::fflush(stdout);
}

int prepare(const Setup &s) {
    const Builder builder(path(s.program_dir), path(s.folder));
    DiscFiles files;
    std::string why;
    print("progress 0.000 Checking your disc");
    if (const DiscState state = read_disc(s.disc, files, why); state != DiscState::ok) {
        print("wrong-input game " + why);
        return state == DiscState::unreadable ? 2 : 3;
    }
    if (!builder.up_to_date()) {
        BuildProgress p;
        std::signal(SIGINT, [](int) { g_stop = true; });
        std::signal(SIGTERM, [](int) { g_stop = true; });
        std::thread worker([&] { builder.build(s.disc, p); });
        std::string said;
        for (float last = 0; !p.finished; std::this_thread::sleep_for(std::chrono::milliseconds(50))) {
            if (g_stop) p.cancel = true;
            const float f = p.fraction;
            const std::string text = p.text();
            if (f - last < 0.005f && text == said) continue;
            char line[200];
            std::snprintf(line, sizeof line, "progress %.3f %.150s", static_cast<double>(last = f), text.c_str());
            print(line), said = text;
        }
        worker.join();
        if (!p.error.empty()) {
            print(p.error);
            return p.cancel ? 4 : 5;
        }
    }
    print("progress 1.000 Ready");
    return 0;
}

#ifdef _WIN32
// A Windows program without a console has no output of its own: a caller's pipe, the console it was started from, or a file.
void connect_output(const fs::path &log) {
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out && out != INVALID_HANDLE_VALUE && GetFileType(out) != FILE_TYPE_UNKNOWN) return;
    static bool console = AttachConsole(ATTACH_PARENT_PROCESS);
    const std::wstring to = console ? L"CONOUT$" : log.wstring();
    if (to.empty()) return;
    (void)_wfreopen(to.c_str(), console ? L"w" : L"a", stdout);
    (void)_wfreopen(to.c_str(), console ? L"w" : L"a", stderr);
}
#endif

void change_folder(const fs::path &p) {
    std::error_code ec;
    fs::create_directories(p, ec);
    fs::current_path(p, ec);
}

int start(std::vector<std::string> &args) {
    const auto flag = [&](const std::string &name) {
        const auto it = std::find(args.begin() + 1, args.end(), name);
        return it != args.end() ? args.erase(it), true : false;
    };
    const auto value = [&](const std::string &name) {
        std::string v;  // the last one counts
        for (auto it = args.begin() + 1; it != args.end();) {
            if (it->starts_with(name + "=")) v = it->substr(name.size() + 1), it = args.erase(it);
            else if (*it == name && it + 1 != args.end()) v = *(it + 1), it = args.erase(it, it + 2);
            else ++it;
        }
        return v;
    };
    if (flag("--help"))
        return print(std::string("Usage: Linda3Recomp [--rom <disc.cue or .bin>] [--data <game folder>] [option]\n"
                                 "  (none)         the first screen: choose the disc and folder, build, play\n"
                                 "  --no-launcher  start the game at once, building it first if needed\n"
                                 "  --prepare      build the game without a window, then stop\n"
                                 "  --version      show the version\n"
                                 "The disc needed is ") + kDiscNeeded + "."), 0;
    if (flag("--version")) return print(std::string("Linda3 Again Recompiled ") + LINDA3_VERSION), 0;

    Setup s;
    s.program_dir = utf8(program_file().parent_path());
    const std::string data = absolute(value("--data")), rom = absolute(value("--rom"));
    bool no_launcher = flag("--no-launcher");
    if (const std::string folder = env("PSX_DATA_DIR"); !folder.empty()) {  // "Restart the game" in the menu: PSXRecomp starts this program again
        s.folder = folder, s.disc = env("LINDA3_DISC"), no_launcher = true;
        for (const char *made : {"--disc", "--game", "--memcard-dir"}) value(made);
    } else {
        read_choices(s);
        if (s.folder.empty()) s.folder = utf8(default_folder());
        if (!data.empty()) s.folder = data;
        if (!rom.empty()) s.disc = rom;
    }
    if (flag("--prepare")) return prepare(s);
    s.hidden = std::find(args.begin(), args.end(), "--hidden-window") != args.end();

    std::string why;
    DiscFiles files;
    if (no_launcher) {
        if (const DiscState state = read_disc(s.disc, files, why); state != DiscState::ok) {
            std::fprintf(stderr, "[setup] %s: %s\n", s.disc.c_str(), why.c_str());
            return state == DiscState::unreadable ? 2 : 3;
        }
        s.build_and_play = !Builder(path(s.program_dir), path(s.folder)).up_to_date();
    }
    for (bool show = !no_launcher || s.build_and_play;; show = true) {
        if (show) {
            const SetupResult result = run_setup(s);
            if (result == SetupResult::no_window) return std::fprintf(stderr, "[setup] this needs a screen; --prepare builds without one\n"), 1;
            if (data.empty() && rom.empty()) write_choices(s);  // (a launcher that names them keeps them itself)
            if (result == SetupResult::quit) return no_launcher ? 4 : 0;
        }
        const Builder builder(path(s.program_dir), path(s.folder));
        char reason[400] = "";
        if (linda3_game_load(utf8(builder.library()).c_str(), reason, sizeof reason)) break;
        std::fprintf(stderr, "[setup] the game code can't be loaded: %s\n", reason);
        if (no_launcher) return 5;
        std::error_code ec;
        fs::remove(builder.library(), ec);  // so that it is built again
        s.message = "The built game can't be loaded. Build it again.";
    }
    if (read_disc(s.disc, files, why) != DiscState::ok) return std::fprintf(stderr, "[setup] %s\n", why.c_str()), 2;

    const fs::path folder = path(s.folder), program = path(s.program_dir), cue = folder / "game" / "linda3.cue";
    std::ofstream(cue, std::ios::binary | std::ios::trunc) << "FILE \"" << files.image << "\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n";
    set_env("PSX_DATA_DIR", s.folder);  // where PSXRecomp keeps its files
    set_env("LINDA3_DISC", s.disc);
    if (env("PSX_REPLAY_RECORD_BOOT").empty()) set_env("PSX_REPLAY_RECORD_BOOT", "0");  // it would read the whole disc at every start
    change_folder(folder / "logs");  // what PSXRecomp writes to the current folder is reports
#ifdef _WIN32
    connect_output(folder / "logs" / "game.log");
#endif
    std::error_code ec;
    fs::create_directories(folder / "saves", ec);
    fs::create_directories(folder / "bios", ec);  // PSXRecomp looks for its OpenBIOS in the folder with its files only
    for (const char *f : {"openbios.bin", "OpenBIOS.LICENSE"}) fs::copy_file(program / "bios" / f, folder / "bios" / f, fs::copy_options::overwrite_existing, ec);
    const std::vector<std::string> own = {"--game", utf8(program / "game.toml"), "--disc", utf8(cue), "--memcard-dir", utf8(folder / "saves"), "--no-launcher"};
    args.insert(args.begin() + 1, own.begin(), own.end());
    return -1;
}

}  // namespace
}  // namespace linda3

extern "C" int psx_title_launcher(int *argc, char ***argv) {
    static std::vector<std::string> args(*argv, *argv + *argc);  // they stay for PSXRecomp
    static std::vector<char *> pointers;
#ifdef _WIN32
    linda3::connect_output({});
    int n = 0;
    if (wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &n)) {  // argv is in the ANSI code page on older systems
        args.clear();
        for (int i = 0; i < n; ++i) args.push_back(linda3::utf8(wide[i]));
        LocalFree(wide);
    }
#endif
    const int code = linda3::start(args);
    if (code >= 0) return code;
    for (std::string &a : args) pointers.push_back(a.data());
    pointers.push_back(nullptr);
    *argc = static_cast<int>(args.size()), *argv = pointers.data();
    return -1;
}
