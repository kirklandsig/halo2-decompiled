// @flags /O2 /Gr
/* GAME_STARTUP.CPP: allocates the 0x1200-byte game globals from the game
   state, sets the floating-point control word, then runs every subsystem's
   first callback */

#include "base_definitions.h"
#include "globals.h"
#include "allocator_storage.h"
#include "crc.h"
#include "game_subsystem_callbacks.h"
#include <string.h>
#include <float.h>

void game_state_allocate_storage(void);

// Allocates the game globals from the game state and calls the startup function of every subsystem.
// @retail 0x137c20
void game_start_subsystems(void)
{
    game_state_allocate_storage();
    long size = 0x1200;
    byte *result = game_state_globals.base_address + game_state_globals.cpu_allocation_size;
    game_state_globals.cpu_allocation_size += size;
    crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, sizeof(size));
    memset(result, 0, 0x1200);
    g_current_game_options = (s_game_options_view *)result;
    g_current_game_options->index = NONE;
    _control87(0x9001f, 0xfffff);
    for (dword i = 0; i < 68; i++)
        g_game_subsystem_callback_table[i].initialize();
}
