// @flags /O1 /Oi /Gr
/* The screen that blocks input while the local players join a network session.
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

/* Shows a dialog for a join that was cancelled or failed; a successful one stays silent. The screen closes when the
   session manager leaves the joining state. */
// @retail 0x24f927
void c_session_join_status_screen::update_tree()
{
	if (!widget_is_transitioning((c_widget *)this))
	{
		long dialog_id = NONE;
		bool leave = false;

		switch (session_join_get_result())
		{
		case _session_join_pending:
		case _session_join_pending_1:
			break;
		case _session_join_cancelled:
			dialog_id = _dialog_join_cancelled;
			break;
		case _session_join_succeeded:
			leave = true;
			break;
		case _session_join_host_not_found:
			dialog_id = _dialog_join_host_not_found;
			leave = true;
			break;
		case _session_join_host_unreachable:
			dialog_id = _dialog_join_host_unreachable;
			leave = true;
			break;
		case _session_join_bad_reply:
			dialog_id = _dialog_join_bad_reply;
			leave = true;
			break;
		case _session_join_game_full:
			dialog_id = _dialog_join_game_full;
			leave = true;
			break;
		case _session_join_not_allowed:
			dialog_id = _dialog_join_not_allowed;
			leave = true;
			break;
		case _session_join_other_version:
			dialog_id = _dialog_join_other_version;
			leave = true;
			break;
		case _session_join_host_busy:
			dialog_id = _dialog_join_host_busy;
			leave = true;
			break;
		default:
			dialog_id = _dialog_join_failed;
			leave = true;
			break;
		}

		if (dialog_id != NONE)
			dialog_ok_show(_window_channel_dialog, dialog_id, k_window_channel_shared_window,
				player_slots_signed_in_mask(), 0, 0);
		if (leave)
			network_session_manager_check_joining_leader();
		if (!network_session_manager_is_joining())
			start_animation(_widget_animation_close);
	}

	((c_widget *)this)->widget_update_tree();
}

// @retail 0x24f9d4
void session_join_status_screen_open()
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	parameters.type = 0;
	parameters.user_flags = 0;
	parameters.channel = _window_channel_submenu;
	parameters.window_slot = k_window_channel_shared_window;
	memset(parameters.id, NONE, sizeof(parameters.id));
	parameters.load = session_join_status_screen_load;
	session_join_status_screen_load(&parameters);
}
