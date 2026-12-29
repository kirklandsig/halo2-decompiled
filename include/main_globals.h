/* The main loop collects requests to change the running game here and handles them
   before the next frame's game ticks. A core load restores the game's memory from a file
   and carries that file name. A structure change carries the index of the requested BSP
   (section of the map). */

#ifndef MAIN_GLOBALS_H
#define MAIN_GLOBALS_H

#include "base_definitions.h"

/* The main loop tests the first two slots of s_main_globals::exit_requests.
   The third has no named use. */
enum
{
	_main_exit_request_disc_demo = 0,	/* opens the menu of the demo disc */
	_main_exit_request_quit,	/* ends the main loop */
	k_main_exit_request_count = 3,
	k_core_file_name_capacity = 0x40
};

/* Requests shared by scripts, the loading screen and the main loop.
   Grouping the flags with the file name keeps flag writes ahead of pointer reads as in the original. */
struct s_main_globals
{
	byte intro_movie_pending;  /* Either a loading screen or the menu gets the first attempt. */
	bool has_load_error;
	byte exit_requests[k_main_exit_request_count];
	byte core_load_pending;  /* Waits for a running game before loading core_file_name. */
	char core_file_name[k_core_file_name_capacity];	/* The last byte always holds the terminator. */
	byte reset_map;  /* Asks for a restart of the loaded map. */
	byte revert_pending;  /* Asks for the last checkpoint to be restored. */
	byte save_map;  /* Write the next checkpoint. */
	byte quit_game;  /* Save and return to the menus. The main loop keeps running. */
	byte player_revert_pending;  /* A player asks for the last checkpoint. The main loop checks the flags in
	                                g_cutscene_globals before setting revert_pending, even outside a cutscene. */
	byte switch_structure_bsp;  /* Asks for the section of the map in requested_bsp_index. */
	byte preserves_revert_sounds;  /* Keeps music across a checkpoint restore, and loops whose sound
	                                  class uses split sends (_sound_class_send_split). */
	byte preserves_cinematic_music;  /* Cinematic music needs both flags to keep playing. */
	byte profile_save_pending;
	byte unknown77;
	short requested_bsp_index;  /* Destination while pending. A switch clears it to NONE.
	                              Cancelling by requesting the current BSP leaves that BSP's index here. */
};

extern s_main_globals main_globals;

#endif
