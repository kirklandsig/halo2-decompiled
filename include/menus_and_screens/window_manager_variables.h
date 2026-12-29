/* Gives separate names to five window manager fields that the original's code also uses as variables.
   They hold the shell mode, three widget depths and the UI clock in milliseconds at the last update.
   The shell mode is the type of the loaded map (e_map_type). Map disposal sets it to NONE with GAME_BUILD.
   In the matching build, the separate shell mode variable keeps the last map type.
   The red, green and blue fields of depth_range hold the near, reference and far depths. The renderer
   measures the near and far limits from the reference depth.

   With GAME_BUILD, each name refers to a field of g_window_manager. The matching build keeps a separate
   variable for each because joining them moves the manager's data and changes the code. */

#ifndef WINDOW_MANAGER_VARIABLES_H
#define WINDOW_MANAGER_VARIABLES_H

#include "base_definitions.h"

#if GAME_BUILD

#include "window_channels.h"

#define g_window_manager_shell_mode (g_window_manager.map_type)
#define g_window_manager_near_depth (g_window_manager.depth_range.red)
#define g_window_manager_reference_depth (g_window_manager.depth_range.green)
#define g_window_manager_far_depth (g_window_manager.depth_range.blue)
/* The shared clock is a signed long. Code that uses this name can take its address and update it as an
   unsigned count. */
#define g_window_manager_time_ms ((dword &)g_window_manager.time_milliseconds)

#define CHECK_WINDOW_MANAGER_VARIABLES \
	CHECK_OFFSET(c_window_manager, map_type, 0x10); \
	CHECK_OFFSET(c_window_manager, depth_range, 0x14); \
	CHECK_OFFSET(c_window_manager, time_milliseconds, 0x20);

#else

extern char g_window_manager_shell_mode;
extern real g_window_manager_near_depth, g_window_manager_reference_depth, g_window_manager_far_depth;
extern dword g_window_manager_time_ms;
#define CHECK_WINDOW_MANAGER_VARIABLES

#endif

#endif
