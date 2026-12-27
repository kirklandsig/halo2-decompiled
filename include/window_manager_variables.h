/* Five fields of the window manager that the original's code also uses as variables of their own: the shell's mode, the
   three depths of the interface and its clock, the milliseconds at the last update.

   The PC version has them in the window manager alone. In the matching build they stay apart, because joining them moves
   the manager's data and changes the code. */

#ifndef WINDOW_MANAGER_VARIABLES_H
#define WINDOW_MANAGER_VARIABLES_H

#include "base_definitions.h"

#if GAME_BUILD

/* The class is in window_channels.h, and few of the files that use a field need it. So the fields are found by their
   addresses on the console, whose window manager is at 0x54d598. CHECK_WINDOW_MANAGER_VARIABLES compares them with the
   class. */
class c_window_manager;
extern c_window_manager g_window_manager;
#define WINDOW_MANAGER_FIELD(type, address) (*(type *)((byte *)&g_window_manager + ((address) - 0x54d598)))
#define g_window_manager_shell_mode WINDOW_MANAGER_FIELD(char, 0x54d5a8)
#define g_window_manager_near_depth WINDOW_MANAGER_FIELD(real, 0x54d5ac)
#define g_window_manager_reference_depth WINDOW_MANAGER_FIELD(real, 0x54d5b0)
#define g_window_manager_far_depth WINDOW_MANAGER_FIELD(real, 0x54d5b4)
#define g_window_manager_time_ms WINDOW_MANAGER_FIELD(dword, 0x54d5b8)

#define CHECK_WINDOW_MANAGER_VARIABLES \
	CHECK_LAYOUT(offsetof(c_window_manager, shell_mode) == 0x54d5a8 - 0x54d598 && \
		offsetof(c_window_manager, depth_range) == 0x54d5ac - 0x54d598 && \
		offsetof(c_window_manager, time_milliseconds) == 0x54d5b8 - 0x54d598);

#else

extern char g_window_manager_shell_mode;
extern real g_window_manager_near_depth, g_window_manager_reference_depth, g_window_manager_far_depth;
extern dword g_window_manager_time_ms;
#define CHECK_WINDOW_MANAGER_VARIABLES

#endif

#endif
