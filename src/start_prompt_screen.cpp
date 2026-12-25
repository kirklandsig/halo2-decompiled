// @flags /O1 /arch:SSE /Gr
/* The "press start" screen that comes before the main menu. A press of start offers to join a game
   from an accepted invitation or offers to sign the player in. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "layout_checks.h"
#include "globals.h"
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "window_channels.h"
#include "online_y_menu.h"

#include "start_prompt_screen.h"
#include "screen_parameters.h"
#include "ui_drawing_and_resources.h"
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
#include "record_pool.h"

/* An image of a bitmap tag. */
struct s_bitmap_view
{
	byte unknown00[0x74];
};

/* A bitmap tag. */
struct s_bitmap_group_view
{
	byte unknown00[0x44];
	long bitmap_count;
	s_bitmap_view *bitmaps;
};
CHECK_OFFSET(s_bitmap_group_view, bitmaps, 0x48);

/* Requests the textures of all images of a bitmap tag, as ui_preload_bitmap_group does. */
static __forceinline void bitmap_tag_load(long tag_index)
{
	if (tag_index != NONE)
	{
		s_bitmap_group_view *group = (s_bitmap_group_view *)g_tag_instances[tag_index & 0xffff].bytes;
		long count = group->bitmap_count;

		for (long i = 0; i < count; i++)
		{
			bitmap_request_texture(&group->bitmaps[i], 0.0f);
		}
	}
}

bool online_get_accepted_game_invite(XONLINE_ACCEPTED_GAMEINVITE *invite);

#if !GAME_BUILD // in the PC version this is a field of the window manager (globals.h)
extern dword g_window_manager_time_ms;
#endif

/* The part of a player slot that tells whether the player is signed in. */
struct s_player_slot_signed_in_view
{
	dword flags0 : 4;
	dword signed_in : 1;
	byte unknown004[0xc70 - 4];
};
CHECK_SIZE(s_player_slot_signed_in_view, 0xc70);

/* The system's clock counts in units of 100 nanoseconds. */
enum { k_file_time_per_second = 10000000 };

class __single_inheritance c_press_start_screen;

/* What the button calls when it is pressed: a method of the screen. */
class c_press_start_handler : public c_list_item_delegate
{
public:
	typedef void (c_press_start_screen::*method_t)(s_controller_reference **controller, long *item);

	c_press_start_handler(c_press_start_screen *owner, method_t method) :
		owner(owner),
		method(method)
	{
	}
	virtual void invoke(s_controller_reference **controller, long *item)
	{
		(owner->*method)(controller, item);
	}

	c_press_start_screen *owner;
	method_t method;
};

class c_press_start_screen : public c_ui_screen
{
public:
	c_press_start_screen(long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	void handle_start(s_controller_reference **controller, long *item);

	c_menu_push_button button;
	c_press_start_handler handler;
};

// @retail 0x22f118
screen_load_proc c_press_start_screen::get_load_proc()
{
	return press_start_screen_open;
}

/* Creates the press start screen and hands it to its window. */
// @retail 0x22f11e
c_ui_screen *__stdcall press_start_screen_open(s_screen_parameters *parameters)
{
	c_press_start_screen *screen;

	parameters->type_bit2 = true;
	screen = new c_press_start_screen(parameters->channel, parameters->window_slot, parameters->user_flags);
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

/* The handler ties a press of the button to handle_start. */
// @retail 0x22f15d
c_press_start_screen::c_press_start_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(9, channel, window_slot, user_flags),
	button(0, user_flags),
	handler(this, &c_press_start_screen::handle_start)
{
}

// @retail 0x22f1b2 deleting c_press_start_screen
// @retail 0x22f1ce destructor c_press_start_screen

// @retail 0x22f4c8
bool c_press_start_screen::handle_event(s_widget_event *event)
{
	return c_ui_screen::handle_event(event);
}

/* Builds the screen around its button. It then ends the online logon, signs all players out, restarts the wait for
   the attract mode and resets the windows of all channels but those of dialogs (1) and menus (5). The volatile variable
   matches the original's code. */
// @retail 0x22f1f7
void c_press_start_screen::load(void *parameters)
{
	c_ui_widget *volatile widget = (c_ui_widget *)ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 1, (c_ui_widget **)&widget, 0, 0 }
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
	window_manager_reset_windows_except_channels_1_and_5();
}

/* Opens the main menu for the first signed-in player once this screen finishes its transition and
   the shared window of channel 3 has no current or pending screen. Every update requests the screen's bitmap
   textures to keep them loaded. */
// @retail 0x22f28c
void c_press_start_screen::update_tree()
{
	s_screen_definition *definition;
	long bitmap_index;

	if (!window_channel_has_screen(&g_window_manager.windows_3[k_window_channel_shared_window]) && !widget_is_transitioning((c_widget *)this))
	{
		long user_index = 0;

		do
		{
			if (TEST_FIELD_BIT(((s_player_slot_signed_in_view *)&g_player_slots[user_index])->signed_in))
			{
				s_screen_parameters parameters;

				parameters.field_c = 0;
				screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, 1 << user_index, _window_channel_menu, k_window_channel_shared_window, (long)main_menu_open);
				parameters.load(&parameters);
				ui_play_sound(_ui_sound_skip_start_prompt);
				break;
			}
			user_index = player_slot_iterate_next(user_index);
		} while (user_index != NONE);
	}
	definition = screen_get_definition(this);
	for (bitmap_index = 0; bitmap_index < definition->bitmap_count; bitmap_index++)
	{
		s_tag_reference volatile *bitmap = &definition->bitmaps[bitmap_index];

		bitmap_tag_load(bitmap->tag_index);
	}
	c_ui_widget::update_tree();
}

/* The first choice of the invitation dialog: opens the sign in screen that goes on to join the game, for the
   players who are signed in. */
// @retail 0x22f36f
bool __stdcall press_start_join_invite_confirmed(void *data)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, 0, player_slots_signed_in_mask(), _window_channel_menu, k_window_channel_shared_window, (long)signin_screen_load_join_invite);
	parameters.load(&parameters);
	return true;
}

/* Opens the profile screen for the user to sign in. It is also the second choice of the dialog about a full
   drive, which goes on without making room. */
// @retail 0x22f3a1
bool __stdcall press_start_sign_in(long controller_index)
{
	player_slot_open_profile_screen(controller_index, transport_is_started());
	return true;
}

/* Offers to join if the time since acceptance is positive and below the invitation timeout.
   Times are in 100-nanosecond units. Otherwise, if nobody is signed in, the player can choose a
   profile or first free space when the drive has fewer than the minimum number of free blocks. */
// @retail 0x22f3b5
void c_press_start_screen::handle_start(s_controller_reference **controller, long *item)
{
	XONLINE_ACCEPTED_GAMEINVITE invite;

	if (online_get_accepted_game_invite(&invite))
	{
		unsigned __int64 now;

		GetSystemTimeAsFileTime((FILETIME *)&now);
		unsigned __int64 accepted = *(unsigned __int64 *)&invite.InviteAcceptTime;
		if (now > accepted && now - accepted < (unsigned __int64)XONLINE_ACCEPTED_GAMEINVITE_EXPIRATION_INTERVAL * k_file_time_per_second)
		{
			s_target_player_selection request;

			request.type = _target_player_friend;
			request.friend_record = invite.InvitingFriend;
			request.friend_record.gameinviteTime = invite.InviteAcceptTime;
			window_manager_set_target_player(&request, _target_player_clan_forget);
			dialog_choice_show(_window_channel_3, _dialog_join_accepted_invite, k_window_channel_shared_window, 1 << (*controller)->controller_index, (dialog_choice_callback)press_start_join_invite_confirmed, 0, 0);
			return;
		}
	}
	if (!TEST_FIELD_BIT(((s_player_slot_signed_in_view *)&g_player_slots[0])->signed_in) &&
		!TEST_FIELD_BIT(((s_player_slot_signed_in_view *)&g_player_slots[1])->signed_in) &&
		!TEST_FIELD_BIT(((s_player_slot_signed_in_view *)&g_player_slots[2])->signed_in) &&
		!TEST_FIELD_BIT(((s_player_slot_signed_in_view *)&g_player_slots[3])->signed_in))
	{
		if (saved_game_storage_has_free_blocks(minimal_storage_size_in_blocks()))
		{
			press_start_sign_in((*controller)->controller_index);
		}
		else
		{
			dialog_choice_show(_window_channel_3, _dialog_no_space_to_play, k_window_channel_shared_window, 1 << (*controller)->controller_index, dialog_callback_dashboard_memory_for_minimum_storage, press_start_sign_in, 0);
		}
	}
}
