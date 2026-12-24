// @flags /O1 /arch:SSE /Gr
/* The "press start" screen that comes before the main menu. A press of start accepts a waiting game
   invitation or signs the user in. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <stddef.h>
#include "globals.h"
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "window_channels.h"
#include "online_y_menu.h"

struct s_message;
void screen_parameters_initialize(s_message *message, word a, dword *id, short b, long c, long d, long e);
void ui_play_sound(long sound);
long ui_definition_get_screen_tag(long screen_id);
s_screen_definition *screen_get_definition(c_ui_screen *screen);
struct s_bitmap_view
{
	byte unknown00[0x74];
};

struct s_bitmap_group_view
{
	byte unknown00[0x44];
	long bitmap_count;
	s_bitmap_view *bitmaps;
};
typedef char assert_bitmap_group_view_bitmaps[(offsetof(s_bitmap_group_view, bitmaps) == 0x48) ? 1 : -1];

D3DTexture *bitmap_request_texture(s_bitmap_view *bitmap, real priority);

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
class c_widget;
bool widget_is_transitioning(c_widget *widget);
long player_slot_iterate_next(long value);
word player_slots_signed_in_mask(void);
bool online_get_accepted_game_invite(XONLINE_ACCEPTED_GAMEINVITE *invite);
long minimal_storage_size_in_blocks();
bool saved_game_storage_has_free_blocks(long blocks);
bool transport_is_started(void);
void player_slot_open_profile_screen(long controller, bool flag);
bool __stdcall dialog_callback_dashboard_memory_for_minimum_storage(long controller);
void online_logon_end(void);
void player_slots_sign_out_all(void);
void window_manager_reset_windows_except_channels_1_and_5(void);
c_ui_screen *__stdcall main_menu_open(s_screen_parameters *parameters);
c_ui_screen *__stdcall signin_screen_load_join_invite(s_screen_parameters *parameters);

extern dword g_attract_mode_idle_start_time;
#if !GAME_BUILD // in the PC version this is a field of the window manager (globals.h)
extern dword g_window_manager_time_ms;
#endif

/* What window_manager_set_target_player takes to select a player: type 2 is a friend. */
struct s_name_request
{
	long type;
	XONLINE_FRIEND target_friend;
	byte unknown[0x78 - 4 - sizeof(XONLINE_FRIEND)];
};

void __stdcall window_manager_set_target_player(s_name_request *request, long flag);

/* a player's slot, for the test whether the player is signed in */
struct s_player_slot_signed_in_view
{
	dword flags0 : 4;
	dword signed_in : 1;
	byte unknown004[0xc70 - 4];
};
typedef char assert_player_slot_signed_in_view_size[(sizeof(s_player_slot_signed_in_view) == 0xc70) ? 1 : -1];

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

/* the press start screen with its one button */
class c_press_start_screen : public c_ui_screen
{
public:
	c_press_start_screen(long a, long b, word user_flags);

	virtual void v3();
	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	void handle_start(s_controller_reference **controller, long *item);

	c_menu_push_button button;
	c_press_start_handler handler;
};

c_ui_screen *__stdcall press_start_screen_open(s_screen_parameters *parameters);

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
	screen = new c_press_start_screen(parameters->a, parameters->b, parameters->user_flags);
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

/* The handler ties a press of the button to handle_start. */
// @retail 0x22f15d
c_press_start_screen::c_press_start_screen(long a, long b, word user_flags) :
	c_ui_screen(9, a, b, user_flags),
	button(0, user_flags),
	handler(this, &c_press_start_screen::handle_start)
{
}

// @retail 0x22f1b2 deleting c_press_start_screen
// @retail 0x22f1ce destructor c_press_start_screen

/* Adds nothing to the handling of events that all screens have. */
// @retail 0x22f4c8
bool c_press_start_screen::v10(s_widget_event *event)
{
	return c_ui_screen::v10(event);
}

/* Builds the screen around its button. It then ends the online logon, signs all players out, restarts the
   wait for the attract mode and resets the windows of all channels but 1 and 5. The volatile variable matches
   the original's code. */
// @retail 0x22f1f7
void c_press_start_screen::v18(void *parameters)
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
	c_ui_widget::v1();
	if (button.parent == this)
	{
		v7(&button);
	}
	online_logon_end();
	player_slots_sign_out_all();
	g_attract_mode_idle_start_time = g_window_manager_time_ms;
	window_manager_reset_windows_except_channels_1_and_5();
}

/* Runs at each update. As soon as a player is signed in, the main menu opens, but not while a dialog is in
   window 4 of channel 3 or this screen is in transition. The textures of the screen's bitmaps are requested
   every time, so that they stay loaded. */
// @retail 0x22f28c
void c_press_start_screen::v3()
{
	s_screen_definition *definition;
	long bitmap_index;

	if (!window_channel_has_screen(&g_window_manager.windows_3[4]) && !widget_is_transitioning((c_widget *)this))
	{
		long user_index = 0;

		do
		{
			if (TEST_FIELD_BIT(((s_player_slot_signed_in_view *)&g_player_slots[user_index])->signed_in))
			{
				s_screen_parameters parameters;

				parameters.field_c = 0;
				screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << user_index, 5, 4, (long)main_menu_open);
				parameters.load(&parameters);
				ui_play_sound(5);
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
	c_ui_widget::v3();
}

/* The first choice of the invitation dialog: opens the sign in screen that goes on to join the game, for the
   players who are signed in. */
// @retail 0x22f36f
bool __stdcall press_start_join_invite_confirmed(void *data)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, player_slots_signed_in_mask(), 5, 4, (long)signin_screen_load_join_invite);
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

/* A press of start. If a game invitation was accepted in the last 15 minutes, a dialog asks whether to join
   that game. Otherwise, when nobody is signed in yet, the user signs in. If the drive has no room for a
   profile, a dialog offers to free some first. The times count units of 100 nanoseconds. */
// @retail 0x22f3b5
void c_press_start_screen::handle_start(s_controller_reference **controller, long *item)
{
	XONLINE_ACCEPTED_GAMEINVITE invite;

	if (online_get_accepted_game_invite(&invite))
	{
		unsigned __int64 now;

		GetSystemTimeAsFileTime((FILETIME *)&now);
		unsigned __int64 accepted = *(unsigned __int64 *)&invite.InviteAcceptTime;
		if (now > accepted && now - accepted < (unsigned __int64)XONLINE_ACCEPTED_GAMEINVITE_EXPIRATION_INTERVAL * 10000000)
		{
			s_name_request request;

			request.type = 2;
			request.target_friend = invite.InvitingFriend;
			request.target_friend.gameinviteTime = invite.InviteAcceptTime;
			window_manager_set_target_player(&request, 1);
			dialog_choice_show(3, 0x7d, 4, 1 << (*controller)->controller_index, (dialog_choice_callback)press_start_join_invite_confirmed, 0, 0);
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
			dialog_choice_show(3, 0x20, 4, 1 << (*controller)->controller_index, dialog_callback_dashboard_memory_for_minimum_storage, press_start_sign_in, 0);
		}
	}
}
