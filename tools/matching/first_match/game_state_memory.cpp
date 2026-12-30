/* Allocate game state memory and update the allocation size checksum (0x123d40 and 0x123d80).

   In the original, functions compiled for speed have game_state_reserve_block inline, and functions compiled for size
   call it. The two files of callers rebuild both kinds:

       python tools/matching/match.py \
           "/O2 /Gr" tools/matching/first_match/game_state_memory.cpp \
                     tools/matching/first_match/game_state_memory_callers_fast.cpp \
           "/O2 /Ob1 /Gr" tools/matching/first_match/crc.cpp \
           "/O1 /Gr" tools/matching/first_match/game_state_memory_callers_small.cpp -- \
           "?game_state_reserve_block@@YIPAXPBD0J@Z=123d40" \
           "?game_state_malloc_aligned@@YIPAXPBD0JJ@Z=123d80" \
           "?physlib_scenery_map_allocate@@YIXXZ=1edbc0" \
           "?hud_state_allocate@@YIXXZ=24c819" \
           "?first_person_weapons_allocate@@YIXXZ=165cc3" \
           "?crc32_add_bytes@@YIXPAKPBXJ@Z=163ba0" \
           "?crc32_build_table@@YIXPAK@Z=163c00"

   - crc.cpp takes /Ob1 here. With /Ob2 the compiler puts crc32_add_bytes inline into game_state_reserve_block, which
     the original does not have.
   - The size is added to the checksum from a local. With the argument's own address it would stay on the stack, where
     the original passes it in a register.
   - Both functions ignore name and type. They remain in the decorated names, but link-time code generation
     drops them from the calls.
   - game_state_malloc_aligned repeats game_state_reserve_block inline to show a one-instruction difference.
     It adds two registers in the opposite order. Calling game_state_reserve_block as in src/saves/game_state_memory.cpp
     gives the original bytes. */

#include "game_state_memory.h"

void crc32_add_bytes(unsigned long *crc_reference, void const *buffer, long buffer_size);

s_game_state_globals game_state_globals;

void *game_state_reserve_block(
	char const *name,
	char const *type,
	long size)
{
	long aligned_size = (size + 3) & ~3;
	void *result = game_state_globals.base_address + game_state_globals.cpu_allocation_size;

	game_state_globals.cpu_allocation_size += aligned_size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &aligned_size, sizeof(aligned_size));

	return result;
}

void *game_state_malloc_aligned(
	char const *name,
	char const *type,
	long size,
	long alignment_bits)
{
	long alignment = 1 << alignment_bits;
	long aligned_size = (size + alignment + 3) & ~3;
	byte *result = game_state_globals.base_address + game_state_globals.cpu_allocation_size;
	long mask;

	game_state_globals.cpu_allocation_size += aligned_size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &aligned_size, sizeof(aligned_size));

	mask = alignment - 1;
	return (void *)((unsigned long)(result + mask) & ~mask);
}
