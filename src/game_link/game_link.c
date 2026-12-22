/* Stands in for the generated game code in the program that is shipped (cmake -DLINDA3_LAUNCHER=ON).
 * PSXRecomp's build looks in the code for what the translator that made it can do. The code built on the player's PC comes from the same
 * translator: psx_native_span.h, psx-direct-memory-v1, psx-observation-edge-v1, psx-pgxp-demand-regions-v2. */
#include "game_link.h"

#include <stdio.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

static const Linda3Game *game;

int linda3_game_load(const char *path, char *why, uint32_t why_size) {
#ifdef _WIN32
    wchar_t wide[4096];
    HMODULE library = MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 4096) ? LoadLibraryExW(wide, NULL, LOAD_WITH_ALTERED_SEARCH_PATH) : NULL;
    if (!library) return snprintf(why, why_size, "Windows error %lu", GetLastError()), 0;
    game = (const Linda3Game *)(void *)GetProcAddress(library, "linda3_game");
#else
    void *library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!library) return snprintf(why, why_size, "%s", dlerror()), 0;
    game = dlsym(library, "linda3_game");
#endif
    if (game && game->abi == LINDA3_GAME_ABI) return 1;
    game = NULL;
    return snprintf(why, why_size, "it belongs to another version of this program"), 0;
}

int psx_dispatch_game_compiled(CPUState *cpu, uint32_t addr) { return game->dispatch(cpu, addr); }
int psx_game_address_in_text(uint32_t addr) { return game->address_in_text(addr); }
int psx_game_is_function_entry(uint32_t addr) { return game->is_function_entry(addr); }
const uint32_t *psx_game_source_page_crc32(uint32_t *count, uint32_t *phys_lo, uint32_t *len) { return game->source_page_crc32(count, phys_lo, len); }
int psx_game_text_native_ok(uint32_t addr) { return game->text_native_ok(addr); }
int psx_game_text_native_ok_full(uint32_t addr) { return game->text_native_ok_full(addr); }
int psx_overlay_dispatch(CPUState *cpu, uint32_t addr) { return game->overlay_dispatch(cpu, addr); }
int psx_overlay_static_can_dispatch(uint32_t addr) { return game->overlay_can_dispatch(addr); }
uint32_t psx_overlay_static_entry_count(void) { return game->overlay_entry_count(); }
int psx_overlay_static_entry_stats(uint32_t index, uint32_t *addr, uint32_t *variants, uint64_t *hits) { return game->overlay_entry_stats(index, addr, variants, hits); }
void psx_overlay_static_get_stats(uint64_t *checks, uint64_t *hits, uint64_t *variant_misses, uint64_t *address_misses) {
    game->overlay_get_stats(checks, hits, variant_misses, address_misses);
}
