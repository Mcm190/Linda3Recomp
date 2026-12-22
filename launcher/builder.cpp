#include "builder.hpp"

#include "disc.hpp"
#include "module_code.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

namespace linda3 {
namespace {

#ifdef _WIN32
constexpr bool kWindows = true;
constexpr const char *kLibrary = "linda3_game.dll", *kExe = ".exe";
#else
constexpr bool kWindows = false;
constexpr const char *kLibrary = "linda3_game.so", *kExe = "";
#endif
constexpr const char *kStamp = "linda3_game.stamp", *kCancelled = "Cancelled.", *kSeeLog = " setup.log in the game folder says why.";

// The compiler is the clang inside zig, called without zig's own driver: that one needs a cache with file locks, which Wine and Proton
// lack, and a C library, which the game's code does not use.
constexpr const char *kFlags[] = {"-nostdinc", "-ffreestanding", "-std=gnu11", "-O3", "-g0", "-w", "-fno-stack-protector", "-ffp-contract=off", "-fno-math-errno"};
constexpr const char *kLinuxFlags[] = {"-target", "x86_64-unknown-linux-gnu", "-fPIC", "-fvisibility=hidden"};
constexpr const char *kWindowsFlags[] = {"-target", "x86_64-unknown-windows-gnu", "-mno-stack-arg-probe"};

std::string read_text(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

bool write_text(const fs::path &p, const std::string &text) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << text;
    f.close();
    return static_cast<bool>(f);
}

std::vector<std::string> lines_of(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    std::vector<std::string> out;
    for (std::string l; std::getline(f, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (!l.empty() && l[0] != '#') out.push_back(l);
    }
    return out;
}

// Runs a program without a window in `folder`, its output added to `log`. Its exit code, -1 when it could not start or was cancelled.
int run(const std::vector<std::string> &args, const fs::path &folder, const fs::path &log, const std::atomic<bool> &cancel) {
#ifdef _WIN32
    std::wstring line;
    for (const std::string &arg : args) {
        if (!line.empty()) line += L' ';
        line += L'"';
        std::size_t slashes = 0;
        for (const wchar_t c : path(arg).wstring()) {
            if (c == L'\\') {
                ++slashes;
                continue;
            }
            line.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
            slashes = 0;
            line += c;
        }
        line.append(slashes * 2, L'\\');
        line += L'"';
    }
    static const HANDLE job = [] {  // everything started here ends with this program, or when it is cancelled
        const HANDLE j = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(j, JobObjectExtendedLimitInformation, &info, sizeof info);
        return j;
    }();
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    const HANDLE out = CreateFileW(log.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    const HANDLE in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in;
    si.hStdOutput = si.hStdError = out;
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, folder.c_str(), &si, &pi);
    if (ok) AssignProcessToJobObject(job, pi.hProcess);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    if (!ok) return -1;
    while (WaitForSingleObject(pi.hProcess, 50) == WAIT_TIMEOUT)
        if (cancel) TerminateProcess(pi.hProcess, 1);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return cancel ? -1 : static_cast<int>(code);
#else
    std::vector<std::string> env;
    for (char **e = environ; *e; ++e)
        if (const std::string s = *e; !s.starts_with("LD_LIBRARY_PATH=")) env.push_back(s);
    std::vector<char *> envp, argv;
    for (std::string &e : env) envp.push_back(e.data());
    envp.push_back(nullptr);
    for (const std::string &a : args) argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_addchdir_np(&files, folder.c_str());
    posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&files, 1, log.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    posix_spawn_file_actions_adddup2(&files, 1, 2);
    posix_spawnattr_t attributes;  // a process group of its own: cancelling reaches all of it
    posix_spawnattr_init(&attributes);
    posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
    posix_spawnattr_setpgroup(&attributes, 0);
    pid_t pid = 0;
    const int error = posix_spawn(&pid, argv[0], &files, &attributes, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&files);
    posix_spawnattr_destroy(&attributes);
    if (error != 0) return -1;
    setpriority(PRIO_PGRP, static_cast<id_t>(pid), 5);
    int status = 0;
    for (bool killed = false;;) {
        const pid_t got = waitpid(pid, &status, WNOHANG);
        if (got == pid) break;
        if (got < 0 && errno != EINTR) return -1;
        if (cancel && !killed) kill(-pid, SIGKILL), killed = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return !cancel && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

// Memory that can be used now, in MB (0: not known).
std::uint64_t free_memory_mb() {
#ifdef _WIN32
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof m;
    return GlobalMemoryStatusEx(&m) ? m.ullAvailPhys >> 20 : 0;
#else
    std::ifstream f("/proc/meminfo");
    for (std::string l; std::getline(f, l);)
        if (l.starts_with("MemAvailable:")) return std::strtoull(l.c_str() + 13, nullptr, 10) >> 10;
    return 0;
#endif
}

}  // namespace

Builder::Builder(const fs::path &program_dir, const fs::path &folder) : builder_(program_dir / "builder"), work_(folder / "game"), log_(folder / "setup.log") {}

fs::path Builder::library() const { return work_ / kLibrary; }

// FNV-1a over all that decides the library, but for the translator and the compiler: of those, only the size, as they are large.
std::string Builder::stamp() const {
    std::uint64_t h = 1469598103934665603ull;
    const auto mix = [&h](const std::string &s) {
        for (const unsigned char c : s) h = (h ^ c) * 1099511628211ull;
        h = (h ^ 0xFF) * 1099511628211ull;
    };
    for (const char *f : kFlags) mix(f);
    std::vector<fs::path> files;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(builder_, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec)) files.push_back(it->path());
    std::sort(files.begin(), files.end());
    for (const fs::path &f : files) {
        const auto size = fs::file_size(f, ec);
        const std::u8string name = f.lexically_relative(builder_).generic_u8string();
        mix(std::string(name.begin(), name.end()));
        mix(size > 2u << 20 ? std::to_string(size) : read_text(f));
    }
    char text[64];
    std::snprintf(text, sizeof text, "linda3-game %016llx\n", static_cast<unsigned long long>(h));
    return text;
}

bool Builder::up_to_date() const {
    std::error_code ec;
    return fs::is_regular_file(library(), ec) && read_text(work_ / kStamp) == stamp();
}

void Builder::build(const std::string &disc, BuildProgress &p) const {
    const auto start = std::chrono::steady_clock::now();
    try {
        p.error = steps(disc, p);
    } catch (const std::exception &e) {
        p.error = std::string("Building the game failed: ") + e.what();
    }
    if (p.cancel) p.error = kCancelled;
    std::error_code ec;
    if (env("LINDA3_KEEP").empty())
        for (const char *d : {"in", "generated", "obj"}) fs::remove_all(work_ / d, ec);
    char line[400];
    std::snprintf(line, sizeof line, "[setup] %.300s after %.1f s\n", p.error.empty() ? "built" : p.error.c_str(), std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    std::fputs(line, stderr);
    std::ofstream(log_, std::ios::app | std::ios::binary) << line;
    p.finished = true;
}

std::string Builder::steps(const std::string &disc, BuildProgress &p) const {
    std::error_code ec;
    const fs::path in = work_ / "in", gen = work_ / "generated", obj = work_ / "obj";
    const fs::path zig = builder_ / (std::string("zig") + kExe), translator = builder_ / (std::string("psxrecomp-game") + kExe);
    for (const fs::path &tool : {zig, translator, builder_ / "game.toml", builder_ / "defines.txt"})
        if (!fs::exists(tool, ec)) return "Part of this program is missing (" + utf8(tool) + "). Unpack the whole download again.";
    const std::string no_write = "Can't write to " + utf8(work_) + ". Choose another folder.";
    fs::create_directories(work_, ec);
    if (ec) return no_write;
    if (const auto space = fs::space(work_, ec); !ec && space.available < 700ull << 20) return "Building the game needs 700 MB of free space in that folder for a moment.";
    fs::remove(work_ / kStamp, ec);
    fs::remove(library(), ec);
    if (ec) return "Can't replace " + utf8(library()) + ". Is the game still running?";
    for (const fs::path &d : {in, gen, obj, in / "disc", in / "module"}) {
        if (d.parent_path() == work_) fs::remove_all(d, ec);
        fs::create_directories(d, ec);
        if (ec) return no_write;
    }
    if (!write_text(log_, std::string("[setup] Linda3 Again Recompiled ") + LINDA3_VERSION + "\n[setup] disc " + disc + "\n")) return no_write;

    p.say("Checking your disc");
    DiscFiles files;
    std::string why;
    if (read_disc(disc, files, why) != DiscState::ok) return why;
    {   // Reading all of it takes a moment, but tells later whether a fault came from a damaged image.
        std::uint32_t crc = 0;
        std::atomic<float> done{0};
        std::atomic<bool> finished{false};
        bool ok = false;
        std::thread reader([&] { ok = image_checksum(files.image, crc, p.cancel, done), finished = true; });
        while (!finished) p.fraction = 0.08f * done, std::this_thread::sleep_for(std::chrono::milliseconds(20));
        reader.join();
        if (p.cancel) return kCancelled;
        if (!ok) return "The disc image can't be read to its end.";
        char line[120];
        std::snprintf(line, sizeof line, "[setup] image CRC-32 %08x%s\n", crc, crc == kImageCrc ? "" : ", but 6a972dbb was expected: the image may be damaged");
        std::ofstream(log_, std::ios::app | std::ios::binary) << line;
        if (crc != kImageCrc) return "Your disc image is damaged or changed: its checksum isn't the one of Linda3 Again (English v0.95.9). Make it again from your disc.";
    }

    p.say("Translating the game's code");
    bool written = write_text(in / "disc" / "SCPS_100.39", files.main_program) && write_text(in / ".gitignore", "*\n");  // PSXRecomp takes the folder with this file as its root
    for (const char *f : {"game.toml", "OpenBIOS.toml", "functions.txt"}) fs::copy_file(builder_ / f, in / f, ec), written = written && !ec;
    if (!written) return no_write;
    set_env("PSX_CPS", "1");
    if (run({utf8(translator), "--config", utf8(in / "game.toml")}, in, log_, p.cancel) != 0) return p.cancel ? kCancelled : std::string("Translating the game's code failed.") + kSeeLog;
    p.fraction = 0.12f;
    std::vector<std::string> module_parts[std::size(kModuleFiles)];
    for (const ModulePart &m : kModuleParts) {
        const fs::path seeds = builder_ / "module" / (std::string(m.name) + ".txt"), program = in / "module" / (std::string(m.name) + ".psx"), out = in / "module" / m.name;
        fs::create_directories(out, ec);
        if (!write_text(program, module_program(files.module, m.name))) return no_write;
        if (run({utf8(translator), utf8(program), "--seeds", utf8(seeds), "--out-dir", utf8(out), "--overlay", "--ws-config", utf8(in / "game.toml"), "--project-root", utf8(in), "--bios-profile", utf8(in / "OpenBIOS.toml")}, in, log_, p.cancel) != 0)
            return p.cancel ? kCancelled : std::string("Translating the subtitle code failed.") + kSeeLog;
        module_parts[m.file].push_back(module_part(read_text(out / (std::string(m.name) + ".psx_full.c")), m.symbols, read_text(seeds)));
    }
    for (int i = 0; i < static_cast<int>(std::size(kModuleFiles)); ++i)
        if (!write_text(gen / ("overlays_static_000" + std::to_string(i) + ".c"), module_file(i, module_parts[i]))) return no_write;
    fs::copy_file(builder_ / "module" / "overlays_static.c", gen / "overlays_static.c", ec);
    if (ec) return no_write;
    p.fraction = 0.14f;

    constexpr double kFixed = 100000;  // what a file costs whatever its size, in bytes of C
    std::vector<std::pair<std::uintmax_t, fs::path>> jobs{{0, builder_ / "game_link" / "game_table.c"}};
    for (const auto &e : fs::directory_iterator(gen, ec))
        if (e.path().extension() == ".c") jobs.emplace_back(e.file_size(ec), e.path());
    if (jobs.size() < 100) return std::string("Translating the game's code made too little.") + kSeeLog;
    std::sort(jobs.begin(), jobs.end(), [](const auto &a, const auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    double total = 0;
    for (const auto &j : jobs) total += static_cast<double>(j.first) + kFixed;

    p.say("Compiling the game for your PC");
    std::vector<std::string> flags = {utf8(zig), "clang"};
    if (kWindows) flags.insert(flags.end(), std::begin(kWindowsFlags), std::end(kWindowsFlags));
    else flags.insert(flags.end(), std::begin(kLinuxFlags), std::end(kLinuxFlags));
    flags.insert(flags.end(), std::begin(kFlags), std::end(kFlags));
    for (const std::string &l : lines_of(builder_ / "defines.txt")) flags.push_back("-D" + l);
    if (kWindows)  // the program's data, which a .dll reaches through the addresses in its import table
        for (const std::string &l : lines_of(builder_ / "host_names.txt"))
            if (l.starts_with("data ")) flags.push_back("-D" + l.substr(5) + "=(*__imp_" + l.substr(5) + ")");
    for (const char *d : {"compiler", "game_link/include", "game_link", "runtime"}) flags.push_back("-I" + utf8(builder_ / d));
    flags.push_back("-I" + utf8(gen));
    unsigned workers = std::clamp(std::thread::hardware_concurrency(), 1u, 64u);
    if (const std::uint64_t mb = free_memory_mb()) workers = std::clamp(static_cast<unsigned>(mb / 250), 1u, workers);  // a compiler takes about 130 MB
    std::atomic<std::size_t> next{0};
    std::atomic<bool> failed{false};
    std::mutex lock;
    double done = 0;
    std::vector<fs::path> objects(jobs.size()), logs;
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < workers; ++t) logs.push_back(obj / ("log" + std::to_string(t) + ".txt"));
    for (unsigned t = 0; t < workers; ++t)
        pool.emplace_back([&, t] {
            for (std::size_t i; !failed && !p.cancel && (i = next++) < jobs.size();) {
                objects[i] = obj / (utf8(jobs[i].second.stem()) + ".o");
                std::vector<std::string> args = flags;
                args.insert(args.end(), {"-c", utf8(jobs[i].second), "-o", utf8(objects[i])});
                if (run(args, obj, logs[t], p.cancel) != 0) failed = true;
                std::lock_guard l(lock);
                done += static_cast<double>(jobs[i].first) + kFixed;
                p.fraction = 0.14f + 0.84f * static_cast<float>(done / total);
            }
        });
    for (std::thread &t : pool) t.join();
    {
        std::ofstream all(log_, std::ios::app | std::ios::binary);
        for (const fs::path &l : logs) all << read_text(l);
    }
    if (p.cancel) return kCancelled;
    if (failed) return std::string("Compiling the game's code failed.") + kSeeLog;

    p.say("Putting it together");
    std::string list;  // in a file: the names are too long for a Windows command line
    for (const fs::path &o : objects) {
        const std::u8string name = o.generic_u8string();
        list += "\"" + std::string(name.begin(), name.end()) + "\"\n";
    }
    if (!write_text(obj / "objects.txt", list)) return no_write;
    const fs::path made = obj / kLibrary;
    const std::vector<std::string> link = kWindows
        ? std::vector<std::string>{utf8(zig), "lld-link", "-lldmingw", "-NOLOGO", "-MACHINE:X64", "-DLL", "-NOENTRY", "-NODEFAULTLIB", "-BREPRO", "-OUT:" + utf8(made), "@" + utf8(obj / "objects.txt"), utf8(builder_ / "host.lib")}
        : std::vector<std::string>{utf8(zig), "ld.lld", "-shared", "-s", "--gc-sections", "-z", "relro", "-z", "now", "-z", "noexecstack", "-o", utf8(made), "@" + utf8(obj / "objects.txt")};
    if (run(link, obj, log_, p.cancel) != 0) return p.cancel ? kCancelled : std::string("Linking the game's code failed.") + kSeeLog;
    fs::rename(made, library(), ec);
    if (ec) return "Can't write " + utf8(library()) + ".";
    if (!write_text(work_ / kStamp, stamp())) return no_write;
    p.fraction = 1.0f;
    p.say("Ready");
    return {};
}

}  // namespace linda3
