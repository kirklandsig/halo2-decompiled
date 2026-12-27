/* Gives separate names to five window manager fields that the original's code also uses as variables.
   They hold the shell's mode, three widget depths and the UI clock in milliseconds at the last update.
   The red, green and blue fields hold the near, reference and far depths. The renderer measures the
   near and far limits from the reference depth.

   The PC version has them in the window manager alone. In the matching build they stay apart, because joining them moves
   the manager's data and changes the code. */

#ifndef WINDOW_MANAGER_VARIABLES_H
#define WINDOW_MANAGER_VARIABLES_H

#include "base_definitions.h"

#if GAME_BUILD

#include "layout_checks.h"
#include "real_math_types.h"

/* The class is in window_channels.h, and few of the files that use a field need it. So the fields are found by their places
   in it. CHECK_WINDOW_MANAGER_VARIABLES compares these with the class. */
class c_window_manager;
extern c_window_manager g_window_manager;
enum
{
	k_window_manager_shell_mode_offset = 0x10,
	k_window_manager_depth_range_offset = 0x14,
	k_window_manager_time_offset = 0x20
};
#define WINDOW_MANAGER_FIELD(type, offset) (*(type *)((byte *)&g_window_manager + (offset)))
#define g_window_manager_shell_mode WINDOW_MANAGER_FIELD(char, k_window_manager_shell_mode_offset)
#define g_window_manager_near_depth WINDOW_MANAGER_FIELD(color3f, k_window_manager_depth_range_offset).red
#define g_window_manager_reference_depth WINDOW_MANAGER_FIELD(color3f, k_window_manager_depth_range_offset).green
#define g_window_manager_far_depth WINDOW_MANAGER_FIELD(color3f, k_window_manager_depth_range_offset).blue
#define g_window_manager_time_ms WINDOW_MANAGER_FIELD(dword, k_window_manager_time_offset)

#define CHECK_WINDOW_MANAGER_VARIABLES \
	CHECK_OFFSET(c_window_manager, shell_mode, k_window_manager_shell_mode_offset); \
	CHECK_OFFSET(c_window_manager, depth_range, k_window_manager_depth_range_offset); \
	CHECK_OFFSET(c_window_manager, time_milliseconds, k_window_manager_time_offset);

#else

extern char g_window_manager_shell_mode;
extern real g_window_manager_near_depth, g_window_manager_reference_depth, g_window_manager_far_depth;
extern dword g_window_manager_time_ms;
#define CHECK_WINDOW_MANAGER_VARIABLES

#endif

#endif
