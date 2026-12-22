#pragma once
// The player's disc image: is it the right game, and the two programs on it. tools/linda3disc.py does the same for developers.
#include <atomic>
#include <cstdint>
#include <string>

namespace linda3 {

inline constexpr const char *kDiscNeeded = "Linda3 Again (English v0.95.9), SCPS-10039";

enum class DiscState { ok, unreadable, wrong_game };
struct DiscFiles { std::string image, main_program, module; };  // the .bin, SCPS_100.39 and SUBTITLE.DAT

// `file`: the .cue, or the .bin itself. `why` is for the player; empty when the disc is right.
DiscState read_disc(const std::string &file, DiscFiles &out, std::string &why);
// The CRC-32 of the whole image, for the log; false when it was stopped or could not be read.
bool image_checksum(const std::string &image, std::uint32_t &crc, const std::atomic<bool> &stop, std::atomic<float> &done);
inline constexpr std::uint64_t kImageSize = 733026672;
inline constexpr std::uint32_t kImageCrc = 0x6A972DBB;

}  // namespace linda3
