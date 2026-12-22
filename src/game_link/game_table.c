/* Compiled on the player's PC with the game's code: the table that the program reads (game_link.h). */
#include "game_link.h"

int psx_dispatch_game_compiled(CPUState *, uint32_t);
int psx_game_address_in_text(uint32_t);
int psx_game_is_function_entry(uint32_t);
const uint32_t *psx_game_source_page_crc32(uint32_t *, uint32_t *, uint32_t *);
int psx_game_text_native_ok(uint32_t);
int psx_game_text_native_ok_full(uint32_t);
int psx_overlay_dispatch(CPUState *, uint32_t);
int psx_overlay_static_can_dispatch(uint32_t);
uint32_t psx_overlay_static_entry_count(void);
int psx_overlay_static_entry_stats(uint32_t, uint32_t *, uint32_t *, uint64_t *);
void psx_overlay_static_get_stats(uint64_t *, uint64_t *, uint64_t *, uint64_t *);

#ifdef _WIN32
int _fltused = 0; /* the C library is not linked: the program gives memcpy and the like */
__declspec(dllexport)
#else
__attribute__((visibility("default")))
#endif
const Linda3Game linda3_game = {LINDA3_GAME_ABI, psx_dispatch_game_compiled, psx_game_address_in_text, psx_game_is_function_entry, psx_game_source_page_crc32,
    psx_game_text_native_ok, psx_game_text_native_ok_full, psx_overlay_dispatch, psx_overlay_static_can_dispatch, psx_overlay_static_entry_count,
    psx_overlay_static_entry_stats, psx_overlay_static_get_stats};
