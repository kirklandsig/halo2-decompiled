// @flags /O1 /arch:SSE /Gr
// The Press Start screen that comes before the main menu. Pressing Start can offer to join a game from
// an accepted invitation or lead to profile selection (handle_start). Once a player is signed in, the screen
// opens the main menu by itself (update_tree).

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "globals.h"
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "window_channels.h"

#include "start_prompt_screen.h"
#include "screen_parameters.h"
#include "ui_drawing_and_resources.h"
#include "bitmap_sequences.h"
#include "window_manager.h"
#include "screen_widget_core.h"
#include "render_device.h"
#include "ui_widgets.h"
#include "player_slots.h"
#include "player_slot_state.h"
#include "saved_game_storage_blocks.h"
#include "transport_state.h"
#include "dialog_callbacks.h"
#include "online_logon.h"
#include "window_manager_events.h"
#include "main_menu.h"
#include "signin_screen.h"
#include "movie_player.h"
#include "screen_ids.h"
#include "window_manager_variables.h"

// Requests the texture of every bitmap in a bitmap tag, the map record that groups the images.
// A tag index of NONE does nothing.
// The texture request loop is inlined here to match the original's code.
// ui_preload_bitmap_group makes an out-of-line call.
static __forceinline void bitmap_tag_load(long tag_index)
{
	if (tag_index != NONE)
	{
		s_bitmap_tag *bitmap = g_tag_instances[tag_index & k_tag_index_mask].bitmap;
		long count = bitmap->bitmap_count;

		for (long i = 0; i < count; i++)
		{
			bitmap_request_texture((s_bitmap_view *)&bitmap->bitmaps[i], 0.0f);
		}
	}
}

bool online_get_accepted_game_invite(XONLINE_ACCEPTED_GAMEINVITE *invite);

enum
{
	k_file_time_per_second = 10000000, // FILETIME counts units of 100 nanoseconds.
	k_title_pane_count = 1,
	k_title_button_count = 1,
	k_opening_flags_none = 0 // e_screen_open_flags
};

class __single_inheritance c_press_start_screen;

// Passes a press of the button on to a method of the screen that owns it.
// The delegate carries the address of the button's short index as a long pointer.
// This screen has only one button and never reads the index.
class c_press_start_handler : public c_list_item_delegate
{
public:
	typedef void (c_press_start_screen::*method_t)(s_widget_event_header **controller, long *button_index);

	c_press_start_handler(c_press_start_screen *owner, method_t method) :
		owner(owner),
		method(method)
	{
	}
	virtual void invoke(s_widget_event_header **controller, long *button_index)
	{
		(owner->*method)(controller, button_index);
	}

	c_press_start_screen *owner;
	method_t method;
};

// The screen with its one button. The handler sends the button's press to handle_start.
class c_press_start_screen : public c_ui_screen
{
public:
	c_press_start_screen(long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual bool on_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	void handle_start(s_widget_event_header **controller, long *unused_button_index);

	c_menu_push_button button;
	c_press_start_handler handler;
};

// Returns press_start_screen_open, with which the screen history can make this screen again.
// @retail 0x22f118
screen_load_proc c_press_start_screen::get_load_proc()
{
	return press_start_screen_open;
}

/* Creates the press start screen, hands it to its window and returns it. The request gets clears_history, so there is
   no way back from it to an earlier screen. */
// @retail 0x22f11e
c_ui_screen *__stdcall press_start_screen_open(s_screen_parameters *parameters)
{
	c_press_start_screen *screen;

	parameters->clears_history = true;
	screen = new c_press_start_screen(parameters->channel, parameters->window_slot, parameters->user_flags);
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the Press Start screen and its button. The button's handler calls handle_start.
// The request selects the channel and window. Each bit in user_flags allows one controller to use the screen.
// @retail 0x22f15d
c_press_start_screen::c_press_start_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_title, channel, window_slot, user_flags),
	button(0, user_flags),
	handler(this, &c_press_start_screen::handle_start)
{
}

// @retail 0x22f1b2 deleting c_press_start_screen
// @retail 0x22f1ce destructor c_press_start_screen

// Uses the standard screen handler and returns true if it or a parent handles the event.
// B and Back request a return to the previous screen. Other events go to the parent.
// @retail 0x22f4c8
bool c_press_start_screen::on_event(s_widget_event *event)
{
	return c_ui_screen::on_event(event);
}

// Builds the screen from its tag and connects its button to handle_start. It signs everyone out,
// requests departure from the party and the match and restarts the wait for attract mode, the movies
// that play while nobody touches a controller. It closes all screens except those in the menu and
// regular dialog windows.
// @retail 0x22f1f7
void c_press_start_screen::load(void *parameters)
{
	// Volatile keeps the screen tag store before the button takes its place.
	c_ui_widget *volatile widget = (c_ui_widget *)ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		k_title_pane_count,
		{
			{ k_title_button_count, (c_ui_widget **)&widget, 0, 0 }
		}
	};

	widget = &button;
	build(&layout);
	delegate_register(&button.handlers, &handler);
	c_ui_widget::initialize();
	if (button.parent == this)
	{
		focus_first_child(&button);
	}

	online_logon_end();
	player_slots_sign_out_all();
	g_attract_mode_idle_start_time = g_window_manager_time_ms;
	window_manager_reset_windows_except_dialogs_and_menus();
}

/* Opens the main menu for the first signed-in player once this screen finishes its transition and
   the shared window for submenus has no current or pending screen. Every update requests the screen's bitmap
   textures to keep them loaded. */
// @retail 0x22f28c
void c_press_start_screen::update_tree()
{
	s_screen_definition *definition;
	long bitmap_index;

	if (!channel_window_has_screen(&g_window_manager.submenu_windows[k_window_channel_shared_window]) &&
		!widget_is_transitioning((c_widget *)this))
	{
		long controller_index = 0;

		do
		{
			if (TEST_FIELD_BIT(g_player_slots[controller_index].signed_in))
			{
				s_screen_parameters parameters;

				parameters.unused0c = 0;
				screen_parameters_initialize(&parameters, k_opening_flags_none, NULL, 1 << controller_index,
					_window_channel_menu, k_window_channel_shared_window, (long)main_menu_open);
				parameters.load(&parameters);
				ui_play_sound(_ui_sound_skip_start_prompt);
				break;
			}
			controller_index = player_slot_iterate_next(controller_index);
		}
		while (controller_index != NONE);
	}

	definition = screen_get_definition(this);
	for (bitmap_index = 0; bitmap_index < definition->bitmap_count; bitmap_index++)
	{
		// Each bitmap's tag index is read through a volatile pointer in the loop to match the original's code.
		s_tag_reference volatile *bitmap = &definition->bitmaps[bitmap_index];

		bitmap_tag_load(bitmap->tag_index);
	}
	c_ui_widget::update_tree();
}

// Opens the sign-in screen to join the inviting player's game and returns true to close the dialog.
// This runs when the player confirms an accepted invitation, even if nobody has signed in yet.
// @retail 0x22f36f
bool __stdcall press_start_join_invite_confirmed(void *unused)
{
	s_screen_parameters parameters;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, k_opening_flags_none, NULL, player_slots_signed_in_mask(),
		_window_channel_menu, k_window_channel_shared_window, (long)signin_screen_load_join_invite);
	parameters.load(&parameters);
	return true;
}

/* Opens the profile screen or warns that online play requires a network, and always returns true to close the dialog.
   As the second choice of the full drive dialog, it lets the player continue without making room. */
// @retail 0x22f3a1
bool __stdcall press_start_sign_in(long controller_index)
{
	player_slot_open_profile_screen(controller_index, transport_is_started());
	return true;
}

// Handles A or Start by offering to join a game from a recently accepted invitation.
// Otherwise, if nobody is signed in, it offers profile selection, warns that a network is required
// or offers a chance to free space on the drive.
// @retail 0x22f3b5
void c_press_start_screen::handle_start(s_widget_event_header **controller, long *unused_button_index)
{
	XONLINE_ACCEPTED_GAMEINVITE invite;

	// Ignore expired invitations and acceptance times at or after the current clock reading.
	if (online_get_accepted_game_invite(&invite))
	{
		// A FILETIME is read as one 64-bit number.
		unsigned __int64 now;

		GetSystemTimeAsFileTime((FILETIME *)&now);
		unsigned __int64 accepted = *(unsigned __int64 *)&invite.InviteAcceptTime;
		if (now > accepted &&
			now - accepted < (unsigned __int64)XONLINE_ACCEPTED_GAMEINVITE_EXPIRATION_INTERVAL * k_file_time_per_second)
		{
			s_target_player_selection request;

			// Sign-in later joins through the saved friend record, without an invitation message.
			request.type = _target_player_friend;
			request.friend_record = invite.InvitingFriend;
			request.friend_record.gameinviteTime = invite.InviteAcceptTime;
			window_manager_set_target_player(&request, _target_player_clan_forget);
			dialog_choice_show(_window_channel_submenu, _dialog_join_accepted_invite, k_window_channel_shared_window,
				1 << (*controller)->controller_index, (dialog_choice_callback)press_start_join_invite_confirmed, NULL, NULL);
			return;
		}
	}

	// With all four slots free, somebody has to sign in first. update_tree handles players already signed in.
	if (!TEST_FIELD_BIT(g_player_slots[0].signed_in) &&
		!TEST_FIELD_BIT(g_player_slots[1].signed_in) &&
		!TEST_FIELD_BIT(g_player_slots[2].signed_in) &&
		!TEST_FIELD_BIT(g_player_slots[3].signed_in))
	{
		if (saved_game_storage_has_free_blocks(minimal_storage_size_in_blocks()))
		{
			press_start_sign_in((*controller)->controller_index);
		}
		else
		{
			dialog_choice_show(_window_channel_submenu, _dialog_no_space_to_play, k_window_channel_shared_window,
				1 << (*controller)->controller_index, dialog_callback_dashboard_memory_for_minimum_storage,
				press_start_sign_in, NULL);
		}
	}
}
