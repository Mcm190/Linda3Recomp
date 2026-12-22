# game.toml for the program that is shipped, and for the translator on the player's PC, where the files lie in other places.
file(READ "${IN}" text)
string(REPLACE "psxrecomp/bios/OpenBIOS.toml" "OpenBIOS.toml" build "${text}")
string(REPLACE "seeds/functions.txt" "functions.txt" build "${build}")
string(REPLACE "out_dir = \"generated\"" "out_dir = \"../generated\"" build "${build}")
file(CONFIGURE OUTPUT "${OUT}/builder/game.toml" CONTENT "${build}" @ONLY)
file(CONFIGURE OUTPUT "${OUT}/game.toml" CONTENT "${text}" @ONLY)
