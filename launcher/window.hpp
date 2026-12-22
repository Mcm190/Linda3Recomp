#pragma once
// The first screen: where the disc image is, where to build the game, then play.
#include <string>

namespace linda3 {

struct Setup {
    std::string disc, folder;  // UTF-8
    std::string program_dir;
    std::string message;          // shown when the window opens
    bool build_and_play = false;  // no questions: build with a progress bar, then play
    bool hidden = false;          // the window is not shown, for tests
};
enum class SetupResult { play, quit, no_window };
SetupResult run_setup(Setup &setup);  // `play`: the disc is right and the game is built

}  // namespace linda3
