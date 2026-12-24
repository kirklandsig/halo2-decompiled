// @flags /O1 /Oi /Gr
/* The screen on which a controller signs in with one of the saved profiles, four of which show at a time. It
   opens either for a local sign-in or for one that also signs the profile in online. */

#include "screen_widgets.h"
#include "loop_allocator.h"
#include <new>

// @retail 0x18f3ba
void *c_profile_mode_list::get_item_data()
{
	return entries;
}

/* the cached profiles of the four items */
// @retail 0x18f3c1
void *c_profile_mode_list::get_items(long *count)
{
	*count = 4;
	return profiles;
}

c_ui_screen *__stdcall profile_mode_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall profile_mode_screen_load_online(s_screen_parameters *parameters);

/* tells the list whether choosing a profile signs it in online */
// @retail 0x18f4f6
void c_profile_mode_screen::v17()
{
	menu.is_online_sign_in = sign_in_online;
}

/* the load procedure that opens this screen again in the same mode */
// @retail 0x18f503
screen_load_proc c_profile_mode_screen::get_load_proc()
{
	return sign_in_online ? profile_mode_screen_load_online : profile_mode_screen_load;
}

// @retail 0x18f533 destructor c_profile_mode_screen

// @retail 0x18f517 deleting c_profile_mode_screen

// @retail 0x18f3f0 destructor c_profile_selection_list_base

/* Lists the saved profiles in four items, each with a cached copy of the profile it shows. */
// @retail 0x18f372
c_profile_mode_list::c_profile_mode_list(word user_flags) : c_profile_selection_list_base(user_flags)
{
}

// @retail 0x18f4bb
c_profile_mode_screen::c_profile_mode_screen(long a, long b, word user_flags) :
 c_screen_with_menu(0xa, a, b, user_flags, &menu),
 menu(user_flags),
 sign_in_online(false)
{
}

/* opens the screen to sign a profile in locally */
// @retail 0x18f42d
c_ui_screen *__stdcall profile_mode_screen_load(s_screen_parameters *parameters)
{
	c_profile_mode_screen *screen;
	void *memory = user_interface_memory_allocate(sizeof(c_profile_mode_screen));
	if (memory)
	    screen = ::new (memory) c_profile_mode_screen(parameters->a, parameters->b, parameters->user_flags);
	else
	    screen = 0;
	screen->is_heap_allocated = true;
	screen->sign_in_online = false;
	((c_ui_screen *)screen)->screen_queue_in_window(parameters);
	return (c_ui_screen *)screen;
}

/* opens the screen to sign a profile in online as well */
// @retail 0x18f474
c_ui_screen *__stdcall profile_mode_screen_load_online(s_screen_parameters *parameters)
{
	c_profile_mode_screen *screen;
	void *memory = user_interface_memory_allocate(sizeof(c_profile_mode_screen));
	if (memory)
	    screen = ::new (memory) c_profile_mode_screen(parameters->a, parameters->b, parameters->user_flags);
	else
	    screen = 0;
	screen->is_heap_allocated = true;
	screen->sign_in_online = true;
	((c_ui_screen *)screen)->screen_queue_in_window(parameters);
	return (c_ui_screen *)screen;
}
