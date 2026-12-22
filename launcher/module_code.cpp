#include "module_code.hpp"

#include <cstdint>
#include <cstdlib>
#include <set>
#include <string_view>

namespace linda3 {
namespace {

constexpr std::uint32_t kLoad = 0x801D3000, kModule = 0x801D3800;

bool word(char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// The address in <prefix>XXXXXXXX, 0 when `name` is something else.
std::uint32_t address_in(std::string_view name, std::string_view prefix) {
    if (name.size() != prefix.size() + 8 || !name.starts_with(prefix)) return 0;
    std::uint32_t v = 0;
    for (const char c : name.substr(prefix.size())) {
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) return 0;
        v = v << 4 | static_cast<std::uint32_t>(d);
    }
    return v;
}

// Calls f(line, rest of the text from the line on) for each line, the line without its end.
template <class F> void each_line(const std::string &s, F f) {
    for (std::size_t at = 0; at < s.size();) {
        const std::size_t end = std::min(s.find('\n', at), s.size());
        f(std::string_view(s).substr(at, end - at), at);
        at = end + 1;
    }
}

constexpr std::string_view kVoid = "void ", kArgs = "(CPUState* cpu)";
std::uint32_t signature(std::string_view line, bool declaration) {
    if (declaration) {
        if (!line.ends_with(';')) return 0;
        line.remove_suffix(1);
    }
    if (!line.starts_with(kVoid) || !line.ends_with(kArgs) || line.size() < kVoid.size() + kArgs.size()) return 0;
    return address_in(line.substr(kVoid.size(), line.size() - kVoid.size() - kArgs.size()), "func_");
}

}  // namespace

std::string module_program(const std::string &subtitle_dat, const std::string &part) {
    std::string p(2048 + (kModule - kLoad), '\0');
    p.replace(0, 8, "PS-X EXE");
    const auto put = [&](std::size_t at, std::uint32_t v) {
        for (int i = 0; i < 4; ++i) p[at + static_cast<std::size_t>(i)] = static_cast<char>(v >> (8 * i));
    };
    put(0x10, static_cast<std::uint32_t>(std::strtoul(part.c_str(), nullptr, 16)));
    put(0x18, kLoad);
    put(0x1C, static_cast<std::uint32_t>(kModule - kLoad + subtitle_dat.size()));
    return p + subtitle_dat;
}

std::string module_part(const std::string &translated, const std::string &symbols, const std::string &seeds) {
    // The module's own functions, and where the last #include ends.
    std::set<std::uint32_t> own;
    std::size_t includes = 0;
    each_line(translated, [&](std::string_view line, std::size_t at) {
        if (const std::uint32_t a = signature(line, false); a >= kLoad) own.insert(a);
        if (line.starts_with("#include")) includes = at + line.size();
    });
    while (includes < translated.size() && translated[includes] == '\n') ++includes;
    if (includes) --includes;

    std::string text = translated.substr(0, includes) + "\n/* ---- Static overlay (B-2): psx_runtime.h already provides call_by_address. */\n\n" + translated.substr(includes);
    std::string out;
    out.reserve(text.size() + text.size() / 4);
    for (std::size_t at = 0; at < text.size();) {
        if ((at == 0 || text[at - 1] == '\n') && text.compare(at, kVoid.size(), kVoid) == 0) {  // declarations of the main program's functions go
            const std::size_t end = std::min(text.find('\n', at), text.size());
            if (const std::uint32_t a = signature(std::string_view(text).substr(at, end - at), true); a && a < kLoad) {
                at = end + 1;
                continue;
            }
        }
        if (!word(text[at])) {
            out += text[at++];
            continue;
        }
        std::size_t end = at;
        while (end < text.size() && word(text[end])) ++end;
        const std::string name = text.substr(at, end - at);
        at = end;
        if (const std::uint32_t a = address_in(name, "func_")) {
            if (own.contains(a)) out += symbols + "_" + name;
            else if (a < kLoad && text.compare(at, 5, "(cpu)") == 0) out += "call_by_address(cpu, 0x" + name.substr(5) + "u)", at += 5;
            else out += name;
        } else if (const std::uint32_t b = address_in(name, "psx_alias_body_"); own.contains(b)) out += symbols + name.substr(3);
        else if (name == "psx_lwl" || name == "psx_lwr" || name == "psx_swl" || name == "psx_swr") out += symbols + "_" + name;
        else out += name;
    }
    constexpr std::string_view kResume = "# resume 0x", kIn = " in 0x";
    each_line(seeds, [&](std::string_view line, std::size_t) {
        if (!line.starts_with(kResume) || line.size() < kResume.size() + 8 + kIn.size() + 8) return;
        const std::string entry(line.substr(kResume.size(), 8)), owner(line.substr(kResume.size() + 8 + kIn.size(), 8));
        out += "\n/* CPS block resume entry owned by 0x" + owner + ". */\nvoid " + symbols + "_func_" + entry + "(CPUState* cpu)\n{\n    cpu->pc = 0x" + entry + "u;\n    " + symbols + "_func_" +
               owner + "(cpu);\n}\n";
    });
    return out;
}

std::string module_file(int file, const std::vector<std::string> &parts) {
    std::string out = "/* Auto-generated overlay dispatch -- do not edit.\n * Rebuild: python3 psxrecomp/tools/compile_overlays.py --static ...\n */\n/* Static overlay translation unit " +
                      std::to_string(file) + ": " + kModuleFiles[file] + " */\n";
    for (const std::string &p : parts) out += p;
    return out;
}

}  // namespace linda3
