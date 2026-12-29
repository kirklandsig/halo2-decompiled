// @flags /O1 /Oi /Gr
/* The screen that shows the status of the local players' attempt to join a network session.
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
#include "screen_ids.h"

void network_session_manager_request_join_cancellation(void);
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

/* Builds the screen with one pane and no buttons, like c_session_joining_screen.
   The definition lookup stands because it records the last missing screen ID. */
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

// Queues the screen in the requested window and returns it.
// @retail 0x24f8c6
c_ui_screen *__stdcall session_join_status_screen_load(s_screen_parameters *parameters)
{
	c_session_join_status_screen *screen = new c_session_join_status_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x24f902
c_session_join_status_screen::c_session_join_status_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_join_status, channel, window_slot, user_flags)
{
}

/* Shows a dialog if the join fails or is canceled and closes the screen once the session
   manager leaves the joining state. Success and failure also request a cancellation, which has
   no effect on a join that has ended. */
// @retail 0x24f927
void c_session_join_status_screen::update_tree()
{
	if (!widget_is_transitioning((c_widget *)this))
	{
		long dialog_id = NONE;
		bool request_cancellation = false;

		// A pending join needs neither a dialog nor a cancellation.
		switch (session_join_get_result())
		{
		case _session_join_pending:
		case _session_join_pending_1:
			break;
		case _session_join_cancelled:
			dialog_id = _dialog_join_cancelled;
			break;
		case _session_join_succeeded:
			request_cancellation = true;
			break;
		case _session_join_host_not_found:
			dialog_id = _dialog_join_host_not_found;
			request_cancellation = true;
			break;
		case _session_join_host_unreachable:
			dialog_id = _dialog_join_host_unreachable;
			request_cancellation = true;
			break;
		case _session_join_bad_reply:
			dialog_id = _dialog_join_bad_reply;
			request_cancellation = true;
			break;
		case _session_join_game_full:
			dialog_id = _dialog_join_game_full;
			request_cancellation = true;
			break;
		case _session_join_not_allowed:
			dialog_id = _dialog_join_not_allowed;
			request_cancellation = true;
			break;
		case _session_join_other_version:
			dialog_id = _dialog_join_other_version;
			request_cancellation = true;
			break;
		case _session_join_host_busy:
			dialog_id = _dialog_join_host_busy;
			request_cancellation = true;
			break;
		default:
			dialog_id = _dialog_join_failed;
			request_cancellation = true;
			break;
		}

		// All signed-in players share the same dialog.
		if (dialog_id != NONE)
			dialog_ok_show(_window_channel_dialog, dialog_id, k_window_channel_shared_window,
				player_slots_signed_in_mask(), 0, 0);
		// The manager acts on this only while the result is pending. The switch above asks only after
		// the join has another result, so nothing changes here.
		if (request_cancellation)
			network_session_manager_request_join_cancellation();
		if (!network_session_manager_is_joining())
			start_animation(_widget_animation_close);
	}

	((c_widget *)this)->widget_update_tree();
}

// Opens the screen in the submenu channel of the window that all players share.
// @retail 0x24f9d4
void session_join_status_screen_open()
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	parameters.open_flags = 0;
	parameters.user_flags = 0;
	parameters.channel = _window_channel_submenu;
	parameters.window_slot = k_window_channel_shared_window;
	memset(&parameters.saved_focus, NONE, sizeof(parameters.saved_focus));
	parameters.load = session_join_status_screen_load;
	session_join_status_screen_load(&parameters);
}
