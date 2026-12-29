// @flags /O1 /Oi /Gr
/* The screen on which a controller signs in with one of the saved profiles, four of which show at a time. It
   opens in one of two modes, for a local sign-in or for one that also signs the profile in online.
   The screen for editing profiles is another one, c_profile_select_screen in profile_select_screen.cpp. Both are
   declared in profile_select_screen.h. c_profile_mode_screen::on_loaded, which chooses the heading of this
   screen, is in profile_select_screen.cpp too. */

#include "profile_select_screen.h"
#include <new>
#include "profile_mode_screen.h"
#include "screen_ids.h"

// Returns the four visible row widgets. The list fills them from the cached profiles that get_companion_entries returns.
// @retail 0x18f3ba
void *c_profile_mode_list::get_item_data()
{
	return entries;
}

// Returns the cached profiles of the visible rows and writes how many there is room for to count.
// @retail 0x18f3c1
void *c_profile_mode_list::get_companion_entries(long *count)
{
	*count = k_profile_mode_row_count;
	return profiles;
}

/* Tells the list whether choosing a profile also starts online sign-in. */
// @retail 0x18f4f6
void c_profile_mode_screen::before_load()
{
	menu.requires_online_sign_in = sign_in_online;
}

/* Returns the procedure that reopens the screen in the same sign-in mode. */
// @retail 0x18f503
screen_load_proc c_profile_mode_screen::get_load_proc()
{
	return sign_in_online ? profile_mode_screen_load_online : profile_mode_screen_load;
}

// @retail 0x18f533 destructor c_profile_mode_screen

// @retail 0x18f517 deleting c_profile_mode_screen

// @retail 0x18f3f0 destructor c_profile_selection_list_base

// Makes an empty list. Its base class fills it with the saved profiles.
// @retail 0x18f372
c_profile_mode_list::c_profile_mode_list(word user_flags) : c_profile_selection_list_base(user_flags)
{
}

// Makes the screen with its list for a local sign-in. profile_mode_screen_load_online changes the mode afterwards.
// @retail 0x18f4bb
c_profile_mode_screen::c_profile_mode_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_profile_mode, channel, window_slot, user_flags, &menu),
	menu(user_flags),
	sign_in_online(false)
{
}

// Creates the screen for local sign-in, queues it in the requested window and returns it.
// As in the original, both loaders write through a null screen if allocation fails.
// @retail 0x18f42d
c_ui_screen *__stdcall profile_mode_screen_load(s_screen_parameters *parameters)
{
	c_profile_mode_screen *screen;
	void *memory = user_interface_memory_allocate(sizeof(c_profile_mode_screen));
	if (memory)
		screen = ::new (memory) c_profile_mode_screen(parameters->channel, parameters->window_slot,
			parameters->user_flags);
	else
		screen = 0;
	screen->is_heap_allocated = true;
	screen->sign_in_online = false;
	((c_ui_screen *)screen)->screen_queue_in_window(parameters);
	return (c_ui_screen *)screen;
}

/* Creates the screen for online sign-in, queues it in the requested window and returns it. */
// @retail 0x18f474
c_ui_screen *__stdcall profile_mode_screen_load_online(s_screen_parameters *parameters)
{
	c_profile_mode_screen *screen;
	void *memory = user_interface_memory_allocate(sizeof(c_profile_mode_screen));
	if (memory)
		screen = ::new (memory) c_profile_mode_screen(parameters->channel, parameters->window_slot,
			parameters->user_flags);
	else
		screen = 0;
	screen->is_heap_allocated = true;
	screen->sign_in_online = true;
	((c_ui_screen *)screen)->screen_queue_in_window(parameters);
	return (c_ui_screen *)screen;
}
