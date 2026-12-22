#include "disc.hpp"

#include "os.hpp"
#include "psx_sha256.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <vector>
#include <zlib.h>

namespace linda3 {
namespace {

constexpr std::size_t kSector = 2352, kHeader = 24, kData = 2048;
constexpr const char *kMain = "SCPS_100.39", *kModule = "SUBTITLE.DAT";
constexpr std::size_t kMainSize = 690176, kModuleSize = 54736;
constexpr const char *kMainSha = "e2c3a8cbd977491e472edbb7c78501ef3264780b5eff5d4c97d81740a8968b20", *kModuleSha = "668ba979596a1648030b8616a6581c682f2d8c793e72b9ed4e94621589a9bd88";

struct Unreadable { std::string why; };

class Image {
public:
    explicit Image(const fs::path &p) : file_(p, std::ios::binary) {
        if (!file_) throw Unreadable{"The disc image can't be opened."};
        const std::string volume = sector(16);
        if (volume.compare(1, 5, "CD001") != 0) throw Unreadable{"This isn't a PlayStation disc image (.cue with .bin)."};
        walk(number(volume, 156 + 2), number(volume, 156 + 10), 0);
    }

    std::string file(const std::string &name) {
        const auto it = files_.find(name);
        return it == files_.end() ? std::string() : read(it->second.first, it->second.second);
    }
    bool has(const std::string &name) const { return files_.contains(name); }

private:
    static std::uint32_t number(const std::string &s, std::size_t at) {
        std::uint32_t v = 0;
        for (int i = 3; i >= 0; --i) v = v << 8 | static_cast<unsigned char>(s[at + static_cast<std::size_t>(i)]);
        return v;
    }
    std::string sector(std::uint32_t n) {
        static const std::string sync = std::string(1, '\0') + std::string(10, '\xFF') + std::string(1, '\0');
        std::string raw(kSector, '\0');
        file_.clear();
        file_.seekg(static_cast<std::streamoff>(n) * static_cast<std::streamoff>(kSector));
        file_.read(raw.data(), static_cast<std::streamsize>(kSector));
        if (file_.gcount() != static_cast<std::streamsize>(kSector) || raw.compare(0, 12, sync) != 0)
            throw Unreadable{"This isn't a PlayStation disc image (.cue with .bin), or part of it is missing."};
        return raw.substr(kHeader, kData);
    }
    std::string read(std::uint32_t start, std::uint32_t size) {
        std::string s;
        for (std::uint32_t i = 0; i * kData < size; ++i) s += sector(start + i);
        s.resize(size);
        return s;
    }
    void walk(std::uint32_t start, std::uint32_t size, int depth) {
        if (depth > 8 || size > 1u << 20) throw Unreadable{"The disc's list of files is damaged."};
        const std::string d = read(start, size);
        for (std::size_t at = 0; at < size;) {
            const std::size_t length = static_cast<unsigned char>(d[at]);
            if (!length) {
                at = (at / kData + 1) * kData;
                continue;
            }
            const std::size_t named = at + 33 <= size ? static_cast<unsigned char>(d[at + 32]) : 256;
            if (at + 33 + named > size) throw Unreadable{"The disc's list of files is damaged."};
            const std::string name = d.substr(at + 33, named);
            const std::uint32_t where = number(d, at + 2), bytes = number(d, at + 10);
            if (name != std::string(1, '\0') && name != "\1") {
                if (d[at + 25] & 2) walk(where, bytes, depth + 1);
                else files_[name.substr(0, name.find(';'))] = {where, bytes};
            }
            at += length;
        }
    }

    std::ifstream file_;
    std::map<std::string, std::pair<std::uint32_t, std::uint32_t>> files_;
};

bool is(const std::string &data, std::size_t size, const char *sha) {
    if (data.size() != size) return false;
    std::uint8_t digest[32];
    psx_sha256_compute(reinterpret_cast<const std::uint8_t *>(data.data()), data.size(), digest);
    std::string text;
    for (const std::uint8_t b : digest) text += "0123456789abcdef"[b >> 4], text += "0123456789abcdef"[b & 15];
    return text == sha;
}

fs::path image_of(const fs::path &given) {
    std::string end = utf8(given.extension());
    std::transform(end.begin(), end.end(), end.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
    if (end != ".cue") return given;
    std::ifstream f(given, std::ios::binary);
    if (!f) throw Unreadable{"The .cue file can't be opened."};
    int lines = 0;
    for (std::string l; lines < 1000 && std::getline(f, l); ++lines) {
        const auto a = l.find('"'), b = l.rfind('"');
        if (a == std::string::npos || b <= a || l.find("FILE") > a) continue;
        const fs::path image = given.parent_path() / path(l.substr(a + 1, b - a - 1));
        std::error_code ec;
        if (!fs::is_regular_file(image, ec)) throw Unreadable{"The .bin that this .cue names isn't there: " + l.substr(a + 1, b - a - 1)};
        return image;
    }
    throw Unreadable{"This .cue names no .bin file."};
}

}  // namespace

DiscState read_disc(const std::string &file, DiscFiles &out, std::string &why) {
    why.clear();
    try {
        std::error_code ec;
        if (file.empty()) throw Unreadable{"Choose your disc image first."};
        if (!fs::is_regular_file(path(file), ec)) throw Unreadable{"There is no such file."};
        const fs::path image = image_of(path(file));
        Image disc(image);
        out.image = utf8(fs::absolute(image, ec).lexically_normal());
        if (!disc.has(kMain)) {
            why = "That's a different game.";
        } else if (!disc.has(kModule)) {
            why = "That's the disc without the translation.";
        } else {
            out.main_program = disc.file(kMain), out.module = disc.file(kModule);
            if (!is(out.main_program, kMainSize, kMainSha) || !is(out.module, kModuleSize, kModuleSha)) why = "That's another version of the disc or the translation.";
            else if (fs::file_size(image, ec) != kImageSize) why = "That disc image has the wrong size.";
            else return DiscState::ok;
        }
        why += std::string(" You need ") + kDiscNeeded + ".";
        return DiscState::wrong_game;
    } catch (const Unreadable &e) {
        why = e.why;
    } catch (const std::exception &) {
        why = "The disc image can't be read.";
    }
    return DiscState::unreadable;
}

bool image_checksum(const std::string &image, std::uint32_t &crc, const std::atomic<bool> &stop, std::atomic<float> &done) {
    std::ifstream f(path(image), std::ios::binary);
    std::vector<char> part(4u << 20);
    std::uint64_t read = 0;
    uLong c = crc32(0, nullptr, 0);
    while (!stop && f) {
        f.read(part.data(), static_cast<std::streamsize>(part.size()));
        c = crc32(c, reinterpret_cast<const Bytef *>(part.data()), static_cast<uInt>(f.gcount()));
        read += static_cast<std::uint64_t>(f.gcount());
        done = static_cast<float>(read) / static_cast<float>(kImageSize);
    }
    crc = static_cast<std::uint32_t>(c);
    return !stop && read == kImageSize;
}

}  // namespace linda3
