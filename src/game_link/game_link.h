#pragma once
/* What the program and the game's own code need from each other. The program that is shipped has no game code in it: linda3_game.so (.dll) is
 * built on the player's PC, takes the names in host_names.txt from the program and hands over this table. */
#include "psx_runtime.h"

#define LINDA3_GAME_ABI 1u

typedef struct {
    uint32_t abi;
    int (*dispatch)(CPUState *, uint32_t);
    int (*address_in_text)(uint32_t);
    int (*is_function_entry)(uint32_t);
    const uint32_t *(*source_page_crc32)(uint32_t *, uint32_t *, uint32_t *);
    int (*text_native_ok)(uint32_t);
    int (*text_native_ok_full)(uint32_t);
    int (*overlay_dispatch)(CPUState *, uint32_t);
    int (*overlay_can_dispatch)(uint32_t);
    uint32_t (*overlay_entry_count)(void);
    int (*overlay_entry_stats)(uint32_t, uint32_t *, uint32_t *, uint64_t *);
    void (*overlay_get_stats)(uint64_t *, uint64_t *, uint64_t *, uint64_t *);
} Linda3Game;

#ifdef __cplusplus
extern "C"
#endif
int linda3_game_load(const char *path, char *why, uint32_t why_size); /* 0: it can't be used, and `why` says it */
