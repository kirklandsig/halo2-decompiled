// @flags /O1 /Gr
/* Up to four local players can sign in here, one per controller. The screen's mode
   determines which game or menu the players enter when they continue. */

#include "base_definitions.h"
#include <string.h>
#include "screen_widgets.h"
#include "window_channels.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "player_slot_sign_in.h"
#include "globals.h"

long ui_definition_get_screen_tag(long screen_id);

/* The virtual table for screen 0x1e is at 0x45a490 in the original. */
class c_4way_signin_screen : public c_ui_screen
{
public:
	c_4way_signin_screen(long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v3();
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	/* Modes 0 and 1 start campaign and split-screen sessions. Modes 2 and 3 open the system link
	   squad browser and the Xbox Live menu. Mode 4 requires an online login to join by invitation. */
	long mode;
};

struct s_player_profile { dword data[0x78]; };
struct s_picture_widget_view;
class c_ui_model_view;
bool controller_is_connected(short index);
void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);
long input_get_gamepad_type(short index);
long player_slot_iterate_next(long index);
void model_widget_show_player(c_ui_model_view *widget, dword const *appearance, long type);
void bitmap_widget_set_frame(s_picture_widget_view *widget, short index);
void widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count);

/* The pragma keeps all calls separate, including item construction, to match the original's code. */
#pragma inline_depth(0)
// Each slot shows the signed-in player's name, model and online status or a prompt for the controller.
// A disconnected controller always shows the empty slot, even if its profile is still signed in.
// @retail 0x252554
void c_4way_signin_screen::v3()
{
    set_user_flags(0xffff);
    s_widget_item items[4];
    long controller = 0;
    do
    {
        bool connected = controller_is_connected((short)controller);
        s_player_slot_sign_in_view *slot;
        bool signed_in;
        if (connected)
        {
            slot = &((s_player_slot_sign_in_view *)g_player_slots)[controller];
            if (TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_player_slots)[controller].signed_in))
                signed_in = true;
            else
                signed_in = false;
        }
        else
            signed_in = false;
        bool live = signed_in && TEST_FIELD_BIT(slot->live);
        dword const *appearance = 0;
        s_player_profile profile;
        long profile_index;
        if (signed_in)
        {
            player_slot_get_profile(controller, &profile, &profile_index);
            appearance = &profile.data[0x46];
            s_widget_item *item = &items[controller];
            item->flags |= 2;
            for (long word_index = 0; word_index < 4; ++word_index)
                item->appearance[word_index] = appearance[word_index];
            item->flags |= 1;
            item->display_text = (long)&profile.data[2];
        }
        long name, connection, warning, live0, live1, live2, model0, model1, active_bitmap, missing_bitmap;
        /* Labels, models and bitmaps each have their own numbering in the screen layout. */
        switch (controller)
        {
        case 0:
            name=2; connection=22; warning=3; live0=10; live1=11; live2=12;
            model0=0; model1=4; active_bitmap=3; missing_bitmap=7;
            break;
        case 1:
            name=4; connection=23; warning=5; live0=13; live1=14; live2=15;
            model0=1; model1=5; active_bitmap=4; missing_bitmap=8;
            break;
        case 2:
            name=6; connection=24; warning=7; live0=16; live1=17; live2=18;
            model0=2; model1=6; active_bitmap=5; missing_bitmap=9;
            break;
        default:
            name=8; connection=25; warning=9; live0=19; live1=20; live2=21;
            model0=3; model1=7; active_bitmap=6; missing_bitmap=10;
            break;
        }
        set_child_value6e(6, (short)name, signed_in);
        c_label_widget_base *text = (c_label_widget_base *)find_child(6, (short)connection, false);
        if (text)
        {
            if (connected)
            {
                if (signed_in)
                    text->is_visible = false;
                else
                {
                    text->is_visible = true;
                    text->widget_text_set_from_screen(0xf00028a);
                }
            }
            else
            {
                text->is_visible = true;
                text->widget_text_set_from_screen(0x1100028b);
            }
        }
        text = (c_label_widget_base *)find_child(6, (short)warning, false);
        if (text)
        {
            if (signed_in)
            {
                text->is_visible = true;
                text->widget_text_set_from_screen(0x1300028c);
            }
            else
                text->is_visible = false;
        }
        set_child_value6e(6, (short)live0, signed_in);
        set_child_value6e(6, (short)live1, live);
        set_child_value6e(6, (short)live2, live);
        c_ui_widget *model = find_child(7, (short)model0, false);
        if (model)
            model_widget_show_player((c_ui_model_view *)model, appearance, 0);
        model = find_child(7, (short)model1, false);
        if (model)
            model_widget_show_player((c_ui_model_view *)model, appearance, 1);
        c_ui_widget *bitmap = find_child(8, (short)active_bitmap, false);
        if (bitmap)
            bitmap->is_visible = signed_in;
        bitmap = find_child(8, (short)missing_bitmap, false);
        if (bitmap)
        {
            bitmap->is_visible = !signed_in;
            if (!signed_in)
            {
                short frame = input_get_gamepad_type((short)controller) > 1 ? (short)(connected != 0) : (short)(connected ? 2 : 0);
                bitmap_widget_set_frame((s_picture_widget_view *)bitmap, frame);
            }
        }
        controller = player_slot_iterate_next(controller);
    } while (controller != NONE);
    widget_populate_item_groups(items, this, 4);
    c_ui_widget::v3();
}
#pragma inline_depth()

// @retail 0x2524cc
c_4way_signin_screen::c_4way_signin_screen(long a, long b, word user_flags) :
	c_ui_screen(0x1e, a, b, user_flags),
	mode(1)
{
}

// @retail 0x2523e3
c_4way_signin_screen *signin_screen_new(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = new c_4way_signin_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	return screen;
}

// @retail 0x2524a8
c_ui_screen *__stdcall signin_screen_load_campaign(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = 0;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x25240c
c_ui_screen *__stdcall signin_screen_load_split_screen(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = 1;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x252433
c_ui_screen *__stdcall signin_screen_load_system_link(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = 2;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x25245a
c_ui_screen *__stdcall signin_screen_load_xbox_live(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = 3;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x252481
c_ui_screen *__stdcall signin_screen_load_join_invite(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = 4;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Returning to this screen from the window history restores the same sign-in mode.
// @retail 0x252b2c
screen_load_proc c_4way_signin_screen::get_load_proc()
{
	switch (mode)
	{
	case 0:
		return signin_screen_load_campaign;
	case 1:
		return signin_screen_load_split_screen;
	case 2:
		return signin_screen_load_system_link;
	case 3:
		return signin_screen_load_xbox_live;
	}
	return signin_screen_load_join_invite;
}

/* The screen starts with no game variant selected. Players choose profiles when they join. */
// @retail 0x2524f8
void c_4way_signin_screen::v18(void *parameters)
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
	c_ui_widget::v1();
	g_window_manager.selected_variant_index = NONE;
	g_window_manager.has_selected_variant = false;
}

c_ui_screen *__stdcall press_start_screen_open(s_screen_parameters *parameters);
short player_slot_count_active(void);
bool online_is_logged_on();
void player_slot_open_profile_screen(long controller, bool flag);

/* The request to return to Press Start carries only the confirming controller's bit. */
// @retail 0x252a32
bool __stdcall signin_screen_back_confirmed(long controller)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, (word)(1 << controller), 5, 4, (long)press_start_screen_open);
	parameters.load(&parameters);
	return true;
}

/* A or Start requests the profile list. An invitation or an existing login selects online sign-in.
   If online play is required and the network is down, a dialog takes the place of the list.
   B or Back asks to return to Press Start only if nobody has signed in. */
// @retail 0x252a67
bool signin_screen_join_pressed(c_4way_signin_screen *screen, s_widget_event *event)
{
	long param = event->param;

	if (param == 0 || param == 12)
	{
		bool live = online_is_logged_on() || screen->mode == 4;

		player_slot_open_profile_screen(event->controller_index, live);
	}
	else if ((param == 1 || param == 13) && player_slot_count_active() == 0)
	{
		dialog_choice_show(3, 0x7e, 4, (1 << event->controller_index), signin_screen_back_confirmed, 0, 0);
	}
	return true;
}

bool window_manager_channel_in_use(long channel);
bool window_manager_return_to_screen(long channel, long index, long value);
void __stdcall window_manager_open_initial_screen(long reason);
short player_slot_count_guests(long controller);
bool session_lobby_host_new_game(bool offline, bool system_link);
void session_lobby_reset_settings(void);
void session_lobby_initialize_game(long mode);
void global_preferences_get_lobby_difficulty(long *value);
void window_manager_set_campaign_difficulty(long value);
bool session_lobby_set_difficulty(short index);
void __stdcall online_message_join_invited_game(long controller_index, void *message, unsigned __int64 value);
c_ui_screen *__stdcall xbox_live_menu_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall network_squad_browser_screen_load_system_link(s_screen_parameters *parameters);


/* A or Start continues to the selected game or menu. B or Back leaves the screen for the last player.
   With several players signed in, a player can sign out only after their guests leave.
   Invitation mode skips the sign-out confirmation dialog. */
// @retail 0x25286d
bool signin_screen_continue_pressed(c_4way_signin_screen *screen, s_widget_event *event)
{
	bool result = true;
	long param = event->param;

	if (param == 0 || param == 12)
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		screen_parameters_initialize((s_message *)&parameters, 0, 0, (word)(1 << event->controller_index), 5, 4, 0);
		switch (screen->mode)
		{
		case 0:
		{
			bool live = online_is_logged_on();

			if (session_lobby_host_new_game(true, live))
			{
				long value;

				session_lobby_reset_settings();
				session_lobby_initialize_game(0);
				global_preferences_get_lobby_difficulty(&value);
				window_manager_set_campaign_difficulty(value);
				g_window_manager.is_campaign_resume_requested = false;
				session_lobby_set_difficulty((short)value);
			}
			break;
		}
		case 1:
			if (session_lobby_host_new_game(true, false))
			{
				session_lobby_initialize_game(2);
			}
			break;
		case 2:
			parameters.load = network_squad_browser_screen_load_system_link;
			break;
		case 3:
			parameters.load = xbox_live_menu_screen_load;
			break;
		case 4:
			if (online_is_logged_on())
			{
				online_message_join_invited_game(event->controller_index, NULL, 0);
				// The next press of A or Start opens the Xbox Live menu.
				screen->mode = 3;
			}
			else
			{
				dialog_ok_show(3, 0x7c, 4, (word)(1 << event->controller_index), 0, 0);
			}
			break;
		}
		if (parameters.load)
		{
			parameters.load(&parameters);
		}
	}
	else if (param == 1 || param == 13)
	{
		if (player_slot_count_active() == 1)
		{
			// Look for the Xbox Live menu first, then the main menu, in the window history.
			if (!window_manager_return_to_screen(5, 4, 0xba) && !window_manager_return_to_screen(5, 4, 6))
			{
				window_manager_open_initial_screen(1);
			}
		}
		else
		{
			long controller = event->controller_index;

			if (player_slot_count_guests(controller) > 0)
			{
				dialog_ok_show(3, 0x88, 4, (word)(1 << controller), 0, 0);
			}
			else
			{
				s_player_slot_profile *profile = player_slot_profile_get(controller);

				if (screen->mode == 4)
				{
					profile->callback = NULL;
					profile->sign_out();
				}
				else
				{
					profile->show_dialog(NULL, 0x30);
				}
			}
			screen->user_flags |= 1 << event->controller_index;
		}
	}
	else
	{
		result = false;
	}
	return result;
}

// A dialog or progress screen on channel 1 blocks input here. Otherwise, button presses (type 5)
// go to the join or continue handler according to the controller's sign-in state.
// @retail 0x252ad7
bool c_4way_signin_screen::v10(s_widget_event *event)
{
	if (!window_manager_channel_in_use(1))
	{
		bool handled;

		if (TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_player_slots)[event->controller_index].signed_in))
		{
			if (event->type != 5)
			{
				return c_ui_screen::v10(event);
			}
			handled = signin_screen_continue_pressed(this, event);
		}
		else
		{
			if (event->type != 5)
			{
				return c_ui_screen::v10(event);
			}
			handled = signin_screen_join_pressed(this, event);
		}
		if (handled)
		{
			return handled;
		}
		return c_ui_screen::v10(event);
	}
	return true;
}
