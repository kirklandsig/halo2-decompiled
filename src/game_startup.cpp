// @flags /O2 /Gr
/* Starting the game's subsystems, once, when the program starts. */

#include "base_definitions.h"
#include "globals.h"
#include "allocator_storage.h"
#include "crc.h"
#include "game_subsystem_callbacks.h"
#include <string.h>
#include <float.h>
#include "game_startup.h"
#include "game_state_memory.h"

// Takes the 0x1200 bytes of the game globals from the game state, so that they are part of every save, and
// calls the startup function of every subsystem in the order of the table. The size goes into the checksum
// of all allocations, by which a saved state of another layout is recognized. The floating point unit is
// set to 53 bits of precision, rounding to nearest, with all exceptions masked.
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
