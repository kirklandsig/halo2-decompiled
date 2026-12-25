// @flags /O1 /Oi /Gr
/* Screen 0xcc blocks input while the local players join a network session.
   It shows any error to the signed-in players and closes when the join ends. */

#include <string.h>
#include "base_definitions.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "dialog_screens.h"
#include "session_join_status_screen.h"
#include "session_lobby.h"
#include "player_slot_state.h"
#include "ui_widgets.h"
#include "window_manager.h"
#include "record_pool.h"

void network_session_manager_check_joining_leader(void);
bool network_session_manager_is_joining(void);

class c_session_join_status_screen : public c_ui_screen
{
public:
	c_session_join_status_screen(long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual bool handle_event(s_widget_event *event) { return true; }
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();
};

/* This screen uses the same single pane as c_session_joining_screen.
   The unused definition lookup matches the original's code. */
void c_session_join_status_screen::load(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, 0, 0 }
		}
	};

	build(&layout);
	c_ui_widget::initialize();
}

// @retail 0x24f8c0
screen_load_proc c_session_join_status_screen::get_load_proc()
{
	return session_join_status_screen_load;
}

// @retail 0x24f8c6
c_ui_screen *__stdcall session_join_status_screen_load(s_screen_parameters *parameters)
{
	c_session_join_status_screen *screen = new c_session_join_status_screen(parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x24f902
c_session_join_status_screen::c_session_join_status_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(0xcc, channel, window_slot, user_flags)
{
}

/* The screen shows a dialog for a cancelled join (2) but stays silent on success (3).
   In either case it waits for the session manager to leave the joining state before closing. */
// @retail 0x24f927
void c_session_join_status_screen::update_tree()
{
	if (!widget_is_transitioning((c_widget *)this))
	{
		long string_handle = NONE;
		bool leave = false;

		switch (session_join_get_result())
		{
		case 0:
		case 1:
			break;
		case 2:
			string_handle = 0x3d;
			break;
		case 3:
			leave = true;
			break;
		/* Results 4 to 6 distinguish a failed lookup, a failed probe and an unreadable reply. */
		case 4:
			string_handle = 0x3e;
			leave = true;
			break;
		case 5:
			string_handle = 0x3f;
			leave = true;
			break;
		case 6:
			string_handle = 0x40;
			leave = true;
			break;
		/* Result 7 means too few open slots. Result 8 means the privacy setting bars entry. */
		case 7:
			string_handle = 0x41;
			leave = true;
			break;
		case 8:
			string_handle = 0x42;
			leave = true;
			break;
		case 9:
			string_handle = 0x43;
			leave = true;
			break;
		/* The target is joining another session, matchmaking, starting a match or playing one. */
		case 10:
			string_handle = 0x45;
			leave = true;
			break;
		default:
			string_handle = 0x44;
			leave = true;
			break;
		}

		if (string_handle != NONE)
			dialog_ok_show(1, string_handle, 4, player_slots_signed_in_mask(), 0, 0);
		if (leave)
			network_session_manager_check_joining_leader();
		if (!network_session_manager_is_joining())
			start_animation(3);
	}

	((c_widget *)this)->widget_update_tree();
}

// @retail 0x24f9d4
void session_join_status_screen_open()
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	parameters.type = 0;
	parameters.user_flags = 0;
	parameters.channel = 3;
	parameters.window_slot = 4;
	memset(parameters.id, NONE, sizeof(parameters.id));
	parameters.load = session_join_status_screen_load;
	session_join_status_screen_load(&parameters);
}
