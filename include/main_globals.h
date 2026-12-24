/* MAIN_GLOBALS.H: the main loop's requests (main.cpp: src/main_requests.cpp
   defines them): loading a core save, restarting or reverting the level,
   saving, quitting and switching structure bsps. They are one structure in
   retail (0x547f28..0x547f7a): the core name's address goes to strncpy, so
   the compiler keeps stores to the flags ahead of loads through pointers. */
#ifndef MAIN_GLOBALS_H
#define MAIN_GLOBALS_H

#include "base_definitions.h"

struct s_main_globals
{
	byte intro_movie_pending;
	bool has_load_error;
	byte exit_requests[3];
	byte core_load_pending;
	char core_file_name[0x40];	/* the last byte stays the terminator */
	byte reset_map;
	byte revert_pending;
	byte save_map;
	byte quit_game;
	byte player_revert_pending;
	byte switch_structure_bsp;
	byte preserves_revert_sounds;
	byte preserves_cinematic_music;
	byte profile_save_pending;
	byte unknown77;
	short requested_bsp_index;
};

extern s_main_globals main_globals;

#endif
