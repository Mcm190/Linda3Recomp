#pragma once
// Turns the program code on the player's disc into linda3_game.so (.dll) for this PC, in <game folder>/game.
#include "os.hpp"

#include <atomic>
#include <mutex>
#include <string>

namespace linda3 {

struct BuildProgress {
    std::atomic<float> fraction{0};
    std::atomic<bool> cancel{false}, finished{false};
    std::string error;  // to be read once `finished`; empty: it worked

    void say(const std::string &s) {
        std::lock_guard l(lock_);
        text_ = s;
    }
    std::string text() const {
        std::lock_guard l(lock_);
        return text_;
    }

private:
    mutable std::mutex lock_;
    std::string text_;
};

class Builder {
public:
    // <program_dir>/builder has the translator, the compiler and what they read (launcher/launcher.cmake).
    Builder(const fs::path &program_dir, const fs::path &folder);
    fs::path library() const;
    bool up_to_date() const;  // false when nothing is built, or another version of this program built it
    void build(const std::string &disc, BuildProgress &p) const;

private:
    std::string steps(const std::string &disc, BuildProgress &p) const;
    std::string stamp() const;
    fs::path builder_, work_, log_;
};

}  // namespace linda3
