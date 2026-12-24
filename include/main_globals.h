/* The main loop collects requests to change the running game here and handles them
   before the next frame's game ticks. A core load also carries a file name, and a
   structure change carries the index of the requested BSP. */
#ifndef MAIN_GLOBALS_H
#define MAIN_GLOBALS_H

#include "base_definitions.h"

/* Grouping the flags with the file name keeps flag writes ahead of pointer reads as in the original. */
struct s_main_globals
{
	byte intro_movie_pending;
	bool has_load_error;
	byte exit_requests[3];	/* Entry 0 opens the disc demo menu. Entry 1 ends the main loop. */
	byte core_load_pending;
	char core_file_name[0x40];	/* The last byte always holds the terminator. */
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
