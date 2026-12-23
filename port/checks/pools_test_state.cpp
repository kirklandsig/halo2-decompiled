/* port/checks/pools_test_state.cpp: for port/checks/test.py, stand-ins in a
   file of their own, as the game's are, for the game's taking of the game
   state's memory (game_state_cache_allocate, src/unknown_214f10.cpp) and
   for its three writes of the whole state: to the disk
   (game_state_cache_write, the same file), to a saved game
   (function_1241b0, src/unknown_123b30.cpp) and packed for a player who
   joins (function_1995a0). Each write copies every byte of the test's
   state, the free records with the others. And the four globals the game's
   caches keep their memory's address in (src/unknown_12c0d0.cpp,
   src/unknown_12d9f0.cpp, src/animation_cache.cpp, src/unknown_218850.cpp),
   which checks.c reads. */

#include "unknown_11c920.h"

extern "C" char *__cdecl port_checks_test_state(long *size);
extern "C" void __cdecl port_checks_test_keep(void);

void *game_state_cache_allocate(long cpu_size, long gpu_size)
{
	long size;
	char *state = port_checks_test_state(&size);
	return cpu_size + gpu_size <= size ? state : 0;
}

void game_state_cache_write(short slot)
{
	(void)slot;
	port_checks_test_keep();
}

struct s_saved_game_read;

void function_1241b0(s_saved_game_read *read)
{
	(void)read;
	port_checks_test_keep();
}

bool function_1995a0(const byte *source, dword source_size, byte *destination, long *packed_size, dword capacity,
	long level)
{
	long size;
	(void)source_size;
	(void)destination;
	(void)packed_size;
	(void)capacity;
	(void)level;
	if ((const char *)source == port_checks_test_state(&size))
		port_checks_test_keep();
	return true;
}

dword g_4e6460;
dword g_4e6494;
dword g_animation_cache_memory;
dword g_502108;
