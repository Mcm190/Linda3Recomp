#pragma once
// The fan translation's own code, LINDA/SUBTITLE.DAT, as C: PSXRecomp's translator makes it and this turns it into what its script
// tools/aot_overlay_pipeline.py writes, byte for byte (tests/test_module_code.py), so a player needs no Python.
#include <string>
#include <vector>

namespace linda3 {

struct ModulePart { const char *name, *symbols; int file; };  // its seeds are aot/module/<name>.txt; `symbols` starts its functions' names
inline constexpr ModulePart kModuleParts[] = {{"801D3800", "ov_001D3000_B8DB425A_6BC6630E", 0},
                                              {"801E0D5C", "ov_frag_001D3000_B8DB425A_801E0D5C", 1},
                                              {"801E0D74", "ov_frag_001D3000_B8DB425A_801E0D74", 1},
                                              {"801E0D8C", "ov_frag_001D3000_B8DB425A_801E0D8C", 1}};
inline constexpr const char *kModuleFiles[] = {"ov_001D3000_B8DB425A_6BC6630E", "ov_frag_001D3000_B8DB425A_fragments"};

std::string module_program(const std::string &subtitle_dat, const std::string &part);  // the PlayStation program the translator reads
// `seeds` is the part's file: its "# resume" lines name the places inside functions that the game also enters.
std::string module_part(const std::string &translated, const std::string &symbols, const std::string &seeds);
std::string module_file(int file, const std::vector<std::string> &parts);

}  // namespace linda3
