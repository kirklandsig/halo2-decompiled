// @flags /O2 /Gr /arch:SSE
/* Allocates, frees and clears the permutation history. It records which permutations (variations) of a sound were
   tried, the last choice and a replay timer, but only for sounds whose class sets uses_separate_history.
   sound_permutations.cpp describes its bits. The game state counts its size and reserves room for it, but the
   history is in an allocation of its own. */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "crc.h"
#include "game_state_memory.h"
#include "sound_permutation_history.h"

/* In bytes. s_sound_pitch_range::history_bit_offset counts bits from the start of this memory. */
enum { k_sound_permutation_history_size = 0x1880 };

byte *g_sound_permutation_history;
dword g_sound_permutation_history_saved_address;	/* of the room reserved in the game state */
void *g_sound_permutation_history_allocation;	/* the same memory as the history, to free it */

// Allocates the sound permutation history separately from the game state.
// Also reserves space for it in the game state, saves that address and includes the history size
// in the game state's allocation size and checksum.
// @retail 0x20aee0
void sound_permutation_history_initialize(void)
{
	long size = k_sound_permutation_history_size;
	dword reserved_address = (dword)g_game_state_globals.base_address + g_game_state_globals.cpu_allocation_size;
	g_game_state_globals.cpu_allocation_size += k_sound_permutation_history_size;
	crc32_add_bytes(&g_game_state_globals.allocation_size_checksum, &size, sizeof(size));
	g_sound_permutation_history_saved_address = reserved_address;
	void *memory = VirtualAlloc(NULL, k_sound_permutation_history_size, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!memory)
	{
		GetLastError();
	}
	g_sound_permutation_history_allocation = memory;
	g_sound_permutation_history = (byte *)memory;
}

// Frees the sound permutation buffer and clears its pointers and game state location.
// @retail 0x20af50
void sound_permutation_history_dispose(void)
{
	if (!VirtualFree(g_sound_permutation_history_allocation, 0, MEM_RELEASE))
	{
		GetLastError();
	}
	g_sound_permutation_history_allocation = NULL;
	g_sound_permutation_history_saved_address = 0;
	g_sound_permutation_history = NULL;
}

// Forgets the permutations that were tried, the last choices and the sound timers, for a new map.
// @retail 0x20af90
void sound_permutation_history_reset(void)
{
	memset(g_sound_permutation_history, 0, k_sound_permutation_history_size);
}
