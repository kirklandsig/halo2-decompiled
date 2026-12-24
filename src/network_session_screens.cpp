// @flags /O1 /Gr
/* The squad browser lets players host a game or join a squad. In the lobby, players can
   change teams and the leader can start the countdown. The matchmaking screen shows the
   search progress, the players gathered so far and the game they will play. */

#include "base_definitions.h"
#include <xtl.h>
#include <stdlib.h>
#include <string.h>
#include "data_array.h"
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "player_slot_sign_in.h"
#include "settings_and_options_screens.h"
#include "player_team_colors.h"
#include "globals.h"

#pragma intrinsic(memset, memcpy, memcmp)

bool session_lobby_is_offline(void);
long session_lobby_get_privacy(void);

#include "session_lobby_screen_forward.h"

struct s_session_screen_state;
long session_lobby_screen_any_team_valid(s_session_screen_state const *screen);
bool network_session_manager_is_leader(void);
bool session_lobby_is_starting(void);
bool network_session_interface_local_machine_is_host(void);

// Only the leader sees Start and Settings. They regain focus when the leader is also the host,
// no local player is choosing a team and the game is not starting.
// @retail 0x250dae
void session_lobby_screen_update_leader_buttons(c_session_lobby_screen *screen)
{
    if (ANIMATION_FLAG(screen->animation, 1))
        return;
    bool connected = network_session_manager_is_leader();
    bool enabled = network_session_manager_is_leader() && !(byte)session_lobby_screen_any_team_valid((s_session_screen_state *)screen) &&
        !session_lobby_is_starting() && network_session_interface_local_machine_is_host();
    c_ui_widget *text = 0;
    switch (screen->mode)
    {
    case 0:
    case 2:
        text = screen->find_child(6, 45, false);
        break;
    case 1:
        text = screen->find_child(6, 40, false);
        break;
    }
    if (connected)
    {
        screen->button0.is_visible = true;
        screen->button1.is_visible = true;
        if (text) text->is_visible = false;
    }
    else
    {
        screen->button0.is_visible = false;
        screen->button1.is_visible = false;
        if (text) text->is_visible = true;
    }
    if (enabled != screen->leader_buttons_enabled)
    {
        if (network_session_manager_is_leader())
        {
            if (enabled)
            {
                if (screen->was_start_button_focused)
                    screen->v7(&screen->button0);
                else
                    screen->v7(&screen->button1);
            }
            else
            {
                screen->was_start_button_focused = screen->button0.is_in_window();
                screen->function_22ecb4_2(true);
            }
        }
        else
            screen->function_22ecb4_2(true);
        screen->leader_buttons_enabled = enabled;
    }
}

struct s_game_variant_setting_category;
struct s_game_variant_setting_definition;
struct s_game_variant_setting_option;
s_game_variant_setting_category *game_variant_settings_find_category(long category_id);
s_game_variant_setting_option *game_variant_setting_find_option(s_game_variant_setting_definition *setting, long value);
long game_variant_read_menu_option(void *base, long index);
void localized_text_copy(long tag_index, long string_handle, word *buffer);
dword unicode_string_length_bounded(word const *text);

struct s_setting_reference_list_view
{
    long id;
    byte unknown04[4];
    long count;
    struct s_reference { long group; long index; } *references;
};

struct s_setting_definition_view
{
    long field_index;
    byte unknown04[8];
    long string_list;
    long title;
};

// The game type selects the list of settings. Each row joins the localized title and value
// with the screen's separator. A missing option leaves the value blank.
// @retail 0x25092c
void game_variant_setting_show_text(s_game_variant *variant, long index, c_ui_widget *widget, word const *separator, word *buffer)
{
    word title[0x100];
    word value[0x100];
    title[0] = 0;
    value[0] = 0;
    long group;
    switch (*(long *)((byte *)variant + 0x44))
    {
    case 1: group = 22; break;
    case 2: group = 23; break;
    case 3: group = 24; break;
    case 4: group = 25; break;
    case 7: group = 28; break;
    case 8: group = 29; break;
    case 9: group = 30; break;
    default: group = NONE; break;
    }
    s_setting_reference_list_view *list = (s_setting_reference_list_view *)game_variant_settings_find_category(group);
    if (list && index >= 0 && index < list->count)
    {
        s_setting_reference_list_view::s_reference const *reference = &list->references[index];
        if (reference->index != NONE)
        {
            s_setting_definition_view *definition = (s_setting_definition_view *)g_tag_instances[reference->index & 0xffff].bytes;
            s_game_variant_setting_option *option = game_variant_setting_find_option((s_game_variant_setting_definition *)definition, game_variant_read_menu_option(variant, definition->field_index));
            localized_text_copy(definition->string_list, definition->title, title);
            if (option)
                localized_text_copy(definition->string_list, *(long *)((byte *)option + 8), value);
        }
    }
    if (widget && (long)unicode_string_length_bounded(title) > 0)
    {
        unicode_string_format(buffer, (word const *)L"%s%s%s", title, separator, value);
        widget->widget_get_text_buffer()->set_text(buffer);
        widget->is_visible = true;
    }
}

/* Each lobby layout has its own privacy label. Offline games hide it. */
// @retail 0x250155
void c_session_lobby_screen::update_privacy_text()
{
	long index;

	switch (mode)
	{
	case 0:
		index = 12;
		break;
	case 1:
		index = 7;
		break;
	case 2:
		index = 12;
		break;
	default:
		index = NONE;
		break;
	}

	c_label_widget_base *text = (c_label_widget_base *)find_text((short)index);
	if (text)
	{
		if (session_lobby_is_offline())
		{
			text->is_visible = false;
		}
		else
		{
			text->is_visible = true;
			switch (session_lobby_get_privacy())
			{
			case 0:
				text->widget_text_set_from_screen(0x4000201);
				break;
			case 1:
				text->widget_text_set_from_screen(0xf000202);
				break;
			case 2:
				text->widget_text_set_from_screen(0x6000203);
				break;
			}
		}
	}
}

// @retail 0x251469
c_matchmaking_list::c_matchmaking_list(word user_flags) :
	c_ui_item_list(user_flags)
{
}

// The pool has room for all 16 player slots, including open and empty slots.
// @retail 0x2514d7
void c_matchmaking_list::v1()
{
	data = user_interface_data_new("matchmaking list", 16, 4);
	if (data)
	{
		record_pool_activate(data);
	}
	((c_widget *)this)->c_widget::v9();
}

// @retail 0x251497 deleting c_matchmaking_list
// @retail 0x2514b5 destructor c_matchmaking_list

c_ui_screen *__stdcall matchmaking_screen_load(s_screen_parameters *parameters);
long network_clock_now(void);

bool g_matchmaking_leave_confirmed;

/* The matchmaking screen's virtual table is at 0x45a398. */
class c_matchmaking_screen : public c_ui_screen
{
public:
	c_matchmaking_screen(long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v3();
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	long get_title();

	long matchmaking_stage;
	long pane_start_time;
	long current_pane;
	long message_refresh_time;
	bool has_checked_message;
	s_lobby_text_buffer texts[6];
	short cached_announcement;
	byte unknown1224[0x1424 - 0x1224];
	c_matchmaking_list list;
};

c_ui_screen *__stdcall postgame_film_statistics_screen_load(s_screen_parameters *parameters);
extern long g_postgame_player_count;

/* The lobby offers the last game's results only if the statistics include at least one player. */
// @retail 0x2510aa
void postgame_lobby_show_last_game_results(long controller_index)
{
	if (g_postgame_player_count > 0)
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << controller_index, 3, 4, (long)postgame_film_statistics_screen_load);
		parameters.load(&parameters);
	}
}

// @retail 0x25137e
screen_load_proc c_matchmaking_screen::get_load_proc()
{
	return matchmaking_screen_load;
}

struct s_picture_widget_view;
void bitmap_widget_set_frame(s_picture_widget_view *widget, short index);
bool voice_port_flag0_only(long port);
bool voice_player_is_speaking(long player_index);

// @retail 0x251963
void player_list_item_hide_voice_icon(c_ui_widget *item)
{
	c_ui_widget *bitmap = item->find_child(8, 0, false);

	if (bitmap)
	{
		bitmap->is_visible = false;
	}
}

/* Frame 0 shows a player speaking, frame 1 shows an idle voice channel and frame 2 shows
   that the player cannot use voice. */
// @retail 0x251977
void player_list_item_show_voice_icon(c_ui_widget *item, long player)
{
	c_ui_widget *bitmap = item->find_child(8, 0, false);

	if (bitmap && player != NONE)
	{
		short index;

		if (voice_port_flag0_only(player))
		{
			index = !voice_player_is_speaking(player);
		}
		else
		{
			index = 2;
		}
		bitmap_widget_set_frame((s_picture_widget_view *)bitmap, index);
		bitmap->is_visible = true;
	}
}

// @retail 0x2519bb
c_ui_screen *__stdcall matchmaking_screen_load(s_screen_parameters *parameters)
{
	c_matchmaking_screen *screen = new c_matchmaking_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2519f7
c_matchmaking_screen::c_matchmaking_screen(long a, long b, word user_flags) :
	c_ui_screen(0xd2, a, b, user_flags),
	matchmaking_stage(0),
	current_pane(0),
	message_refresh_time(network_clock_now()),
	has_checked_message(false),
	cached_announcement(0),
	list(user_flags)
{
	g_matchmaking_leave_confirmed = false;
}

// @retail 0x251a73 deleting c_matchmaking_screen
// @retail 0x251a91 destructor c_matchmaking_screen

// @retail 0x2523b7
bool __stdcall dialog_callback_accept(long controller)
{
	return true;
}

/* The browser shows five rows at a time, with room for 32 results and a row for creating a squad.
   The squad list's virtual table is at 0x45a500. */
class c_squad_browser_list : public c_ui_item_list
{
public:
	c_squad_browser_list(word user_flags, bool alternate);

	virtual void v2();
	virtual void v3();
	virtual bool v10(s_widget_event *event) { return c_ui_item_list::v10(event); }
	virtual long get_item_count() { return 5; }
	virtual void v20(c_ui_widget *item, long unused);
	virtual void *get_item_data() { return items; }

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[5];
	long value308;
	c_list_item_handler handler;
	bool searching;
	bool alternate;
};

/* The squad browser's virtual table is at 0x45a558. */
class c_network_squad_browser_screen : public c_screen_with_menu
{
public:
	c_network_squad_browser_screen(long a, long b, word user_flags, bool alternate);

	virtual void v2();
	virtual bool v10(s_widget_event *event);
	virtual void v3();
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_squad_browser_list list;
	bool alternate;
	bool is_search_open;
	bool value93e;
};

void __stdcall network_squad_browser_rebuild_items(c_squad_browser_list *list);
bool session_lobby_host_new_game(bool offline, bool system_link);
void session_lobby_initialize_game(long mode);
void session_search_menu_join(long index);
bool session_search_menu_has_result(long index);
byte *session_search_menu_get_description(long index);
word player_slots_signed_in_mask(void);
void ui_play_sound(long sound);

/* Only rows for existing squads have an index into the current search. */
struct s_network_squad_datum
{
	short salt;
	short unknown02;
	long index;
	bool create;
	byte unknown09[3];
};

/* The browser reads the game settings and player list from the squad's search result. */
struct s_network_squad
{
	byte unknown00[0xa0];
	/* Category zero selects the campaign map and difficulty in the preview. */
	long category;
	byte unknowna4[4];
	long coop_challenge_level;
	long map_key;
	bool has_teams;
	byte unknownb1[0xbc - 0xb1];
	short player_count;
	byte unknownbe[0x17e - 0xbe];
	word player_names[16][0x20];
	byte unknown57e[0x5c0 - 0x57e];
	short player_teams[16];
	dword player_appearances[16][4];
};

long g_network_squad_browser_focused_index = NONE;

// @retail 0x252b72
c_squad_browser_list::c_squad_browser_list(word user_flags, bool alternate) :
	c_ui_item_list(user_flags),
	value308(0),
	handler(this, (list_item_method)&c_squad_browser_list::handle_item)
{
	g_network_squad_browser_focused_index = NONE;
	searching = false;
	this->alternate = alternate;
	data = user_interface_data_new("network squad list", 0x21, 0xc);
	record_pool_activate(data);
	network_squad_browser_rebuild_items(this);
	delegate_register(&item_handlers, &handler);
}

// The first row opens a new lobby. Selecting a search result checks that the squad still exists
// and has fewer than 16 players before trying to join.
// @retail 0x2530ec
void c_squad_browser_list::handle_item(s_controller_reference **controller, long *item)
{
	if (data && *item != NONE)
	{
		s_network_squad_datum *datum = &((s_network_squad_datum *)data->data)[*item & 0xffff];

		if (datum->create)
		{
			if (session_lobby_host_new_game(0, alternate))
			{
				session_lobby_initialize_game(2);
			}
		}
		else
		{
			long index = datum->index;
			s_network_squad *squad;

			if (index != NONE && session_search_menu_has_result(index) && (squad = (s_network_squad *)session_search_menu_get_description(index)) != 0)
			{
				if (squad->player_count >= 16)
				{
					dialog_ok_show(1, 0x41, 4, player_slots_signed_in_mask(), 0, 0);
				}
				else
				{
					session_search_menu_join(index);
					return;
				}
			}
			ui_play_sound(2);
		}
	}
}

// The browser tracks the focused search result by its index after each refresh.
// @retail 0x252ea0
void c_squad_browser_list::v3()
{
	long datum_index;

	network_squad_browser_rebuild_items(this);
	datum_index = get_focused_datum();
	if (datum_index != NONE && data)
	{
		g_network_squad_browser_focused_index = ((s_network_squad_datum *)data->data)[datum_index & 0xffff].index;
	}
	((c_widget *)this)->c_widget::v11();
}

long session_search_menu_next(long start);
void session_search_menu_set_running(bool start);
struct s_session_search_result
{
	byte unknown00[0x44];
	bool reply_received;
};
s_session_search_result *session_search_results_get(long index);
struct s_network_address_and_port;
bool transport_get_title_address(XNADDR *xnaddr, s_network_address_and_port *address);

struct s_network_squad_address_view
{
	byte unknown00[0x70];
	XNADDR address;
};

/* The browser filters out replies from its own address. A change in the number of rows
   or a missing record makes it reassign the visible rows and restore focus. */
// @retail 0x252ed8
void __stdcall network_squad_browser_rebuild_items(c_squad_browser_list *list)
{
	c_squad_browser_list **list_reference = &list;

	if (list->data)
	{
		session_search_menu_set_running(list->searching);
		if (list->searching)
		{
			XNADDR address;
			bool have_address = transport_get_title_address(&address, NULL);
			long focused = list->get_focused_datum();
			long old_count;
			long datum_index;
			s_network_squad_datum *datum;
			long index;
			bool changed;
			unsigned long i;

			if (focused == NONE)
			{
				focused = record_pool_next_used(list->data, focused);
			}
			old_count = list->data->actual_count;
			record_pool_release_all(list->data);
			datum_index = record_pool_allocate(list->data);
			datum = &((s_network_squad_datum *)list->data->data)[datum_index & 0xffff];
			datum->index = NONE;
			datum->create = true;
			for (index = session_search_menu_next(NONE); index != NONE; index = session_search_menu_next(index))
			{
				bool own = false;
				s_network_squad_address_view *squad;
				s_session_search_result *entry;

				if (session_search_menu_has_result(index))
				{
					squad = (s_network_squad_address_view *)session_search_menu_get_description(index);
					entry = session_search_results_get(index);
				}
				else
				{
					squad = NULL;
					entry = NULL;
				}
				if (have_address && squad)
				{
					own = memcmp(&squad->address, &address, sizeof(address)) == 0;
				}
				if (entry && entry->reply_received && !own)
				{
					datum_index = record_pool_allocate(list->data);
					if (datum_index == NONE)
					{
						break;
					}
					datum = &((s_network_squad_datum *)list->data->data)[datum_index & 0xffff];
					datum->create = false;
					datum->index = index;
				}
			}
			changed = list->items[0].datum_index == NONE || old_count != list->data->actual_count;
			for (i = 0; i < 5; i++)
			{
				if (changed)
				{
					break;
				}
				if (list->items[i].datum_index == NONE)
				{
					return;
				}
				if (!record_pool_lookup(list->data, list->items[i].datum_index))
				{
					changed = true;
				}
			}
			if (changed)
			{
				for (i = 0; i < 5; i++)
				{
					list->items[i].datum_index = NONE;
				}
				datum_index = record_pool_next_used(list->data, NONE);
				for (i = 0; i < 5 && datum_index != NONE; i++)
				{
					list->items[i].datum_index = datum_index;
					datum_index = record_pool_next_used(list->data, datum_index);
				}
				list->select_datum(focused);
			}
		}
	}
}

struct s_network_squad_item_view
{
	byte unknown00[0x14];
	short state;
	byte unknown16[2];
	word name[0x40];
	byte unknown98[0x9e - 0x98];
	short game_type;
};

// The first row needs only a label. A squad row pairs the name with a description
// chosen from the game type and the current session state.
// @retail 0x252c6a
void c_squad_browser_list::v20(c_ui_widget *item, long unused)
{
	c_ui_widget *name_text = item->find_child(6, 0, false);
	c_ui_widget *game_text = item->find_child(6, 1, false);
	long datum_index = widget_item(item)->datum_index;

	if (datum_index != NONE)
	{
		s_network_squad_datum *datum = &((s_network_squad_datum *)data->data)[datum_index & 0xffff];

		if (name_text)
		{
			if (datum->create)
			{
				((c_label_widget_base *)name_text)->widget_text_set_from_screen(0xf000236);
			}
			else
			{
				long index = datum->index;
				word *name = L"";
				s_network_squad_item_view *squad;

				if (index != NONE && session_search_menu_has_result(index) && (squad = (s_network_squad_item_view *)session_search_menu_get_description(index)) != 0)
				{
					name = squad->name;
				}
				name_text->widget_get_text_buffer()->set_text(name);
			}
		}
		if (game_text)
		{
			game_text->widget_get_text_buffer()->set_text(L"");
			if (!datum->create)
			{
				long index = datum->index;
				s_network_squad_item_view *squad;

				if (index != NONE && session_search_menu_has_result(index) && (squad = (s_network_squad_item_view *)session_search_menu_get_description(index)) != 0)
				{
					long string_handle = 0;
					bool state0 = squad->state == 0;
					bool state1 = squad->state == 1;
					bool state2 = squad->state == 2;

					switch (squad->game_type)
					{
					case 0:
						if (state0)
						{
							string_handle = 0x9000238;
						}
						else if (state1)
						{
							string_handle = 0xb00023f;
						}
						else if (state2)
						{
							string_handle = 0xb000246;
						}
						break;
					case 1:
						if (state0)
						{
							string_handle = 0x9000239;
						}
						else if (state1)
						{
							string_handle = 0xb000240;
						}
						else if (state2)
						{
							string_handle = 0xb000247;
						}
						break;
					case 6:
						if (state0)
						{
							string_handle = 0x1000023a;
						}
						else if (state1)
						{
							string_handle = 0x12000241;
						}
						else if (state2)
						{
							string_handle = 0x12000248;
						}
						break;
					case 2:
					case 7:
						if (state0)
						{
							string_handle = 0x1200023c;
						}
						else if (state1)
						{
							string_handle = 0x14000243;
						}
						else if (state2)
						{
							string_handle = 0x1400024a;
						}
						break;
					case 3:
					case 8:
						if (state0)
						{
							string_handle = 0xb00023d;
						}
						else if (state1)
						{
							string_handle = 0xd000244;
						}
						else if (state2)
						{
							string_handle = 0xd00024b;
						}
						break;
					case 4:
					case 9:
						if (state0)
						{
							string_handle = 0xd00023e;
						}
						else if (state1)
						{
							string_handle = 0xf000245;
						}
						else if (state2)
						{
							string_handle = 0xf00024c;
						}
						break;
					}
					((c_label_widget_base *)game_text)->widget_text_set_from_screen(string_handle);
				}
			}
		}
	}
}

// @retail 0x252c0a deleting c_squad_browser_list
// @retail 0x252c28 destructor c_squad_browser_list

// Closing the list clears the selection shared with the browser.
// @retail 0x252c5e
void c_squad_browser_list::v2()
{
	g_network_squad_browser_focused_index = NONE;
	((c_widget *)this)->c_widget::v10();
}

c_ui_screen *__stdcall network_squad_browser_screen_load_system_link(s_screen_parameters *parameters);
c_ui_screen *__stdcall network_squad_browser_screen_load_online(s_screen_parameters *parameters);

// @retail 0x253185
c_ui_screen *__stdcall network_squad_browser_screen_load_system_link(s_screen_parameters *parameters)
{
	c_network_squad_browser_screen *screen = new c_network_squad_browser_screen(parameters->a, parameters->b, parameters->user_flags, false);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2531c9
c_ui_screen *__stdcall network_squad_browser_screen_load_online(s_screen_parameters *parameters)
{
	c_network_squad_browser_screen *screen = new c_network_squad_browser_screen(parameters->a, parameters->b, parameters->user_flags, true);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// System link and online searches share a layout. Setting alternate selects the online search.
// @retail 0x253221
c_network_squad_browser_screen::c_network_squad_browser_screen(long a, long b, word user_flags, bool alternate) :
	c_screen_with_menu(0xd, a, b, user_flags, &list),
	list(user_flags, alternate)
{
	this->alternate = alternate;
	is_search_open = false;
	value93e = false;
}

// @retail 0x253268 deleting c_network_squad_browser_screen
// @retail 0x253286 destructor c_network_squad_browser_screen

// @retail 0x25320d
screen_load_proc c_network_squad_browser_screen::get_load_proc()
{
	return alternate ? network_squad_browser_screen_load_online : network_squad_browser_screen_load_system_link;
}

long ui_definition_get_screen_tag(long screen_id);

// The player list occupies the first pane when the matchmaking screen opens.
// @retail 0x251aa6
void c_matchmaking_screen::v18(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, &list, 0 }
		}
	};

	build(&layout);
	c_ui_widget::v1();
}

bool network_session_manager_is_leader(void);
byte session_leader_is_in_settings(void);
bool session_leader_set_editing(byte value);

/* The leader's editing flag stays set until the last screen in channel 3, window 4 closes. */
// @retail 0x2507dc
void session_lobby_clear_leader_in_settings(void)
{
	if (network_session_manager_is_leader() && session_leader_is_in_settings() && !window_channel_has_screen(&g_window_manager.windows_3[4]))
	{
		session_leader_set_editing(0);
	}
}

byte *network_session_interface_get_data_4db0(void);
bool session_lobby_get_map(long *a, long *b);
long session_lobby_get_mode(void);
void session_lobby_restore_custom_game(void);
bool session_lobby_is_custom_game(void);
long session_matchmaking_get_stage(void);
long network_session_manager_get_value49ac(void);
short player_slot_count_signed_in_non_guests(void);
short player_slot_count_active(void);
bool player_slot_is_guest(long player);
void session_lobby_begin_leave(long controller);
short player_slot_count_guests(long controller);
long session_party_machine_count(void);
bool session_party_transfer_leadership(long player_index);
bool session_lobby_interrupt_countdown(long controller, long value);
c_ui_screen *window_manager_open_channel_3_screen(word user_flags, long load);
c_ui_screen *__stdcall squad_leader_screen_load(s_screen_parameters *parameters);

/* The map stores a separate team limit for each game type. */
struct s_session_entry_view
{
	byte unknown00[0xc54];
	byte counts[16];
};

struct s_entry_c;
s_entry_c *level_find_multiplayer_map(long key);

/* The lobby needs both a map and variant data. If the map has no campaign ID,
   the variant must specify a game type from 1 through 9. */
// @retail 0x2510e1
bool session_lobby_has_valid_game(void)
{
	bool result = false;
	byte *data = network_session_interface_get_data_4db0();
	long a;
	long b;

	if (session_lobby_get_map(&a, &b) && data)
	{
		if (a != NONE)
		{
			result = true;
		}
		else
		{
			long index = *(long *)(data + 0x44);

			if (index >= 1 && index <= 9)
			{
				result = true;
			}
		}
	}
	return result;
}

// Custom games reuse the saved map and variant, falling back to the first map and default rules.
// This always returns true so the lobby can clear its invalid settings flag.
// @retail 0x251121
bool session_lobby_repair_custom_game(void)
{
	switch (session_lobby_get_mode())
	{
	case 1:
	case 3:
	case 5:
		session_lobby_restore_custom_game();
		break;
	}
	return true;
}

/* The team selector always has at least one choice, even if the map or game type is missing. */
// @retail 0x251139
long session_lobby_get_maximum_teams(void)
{
	if (session_lobby_has_valid_game())
	{
		byte *data = network_session_interface_get_data_4db0();
		long a;
		long b;
		s_session_entry_view *entry;

		session_lobby_get_map(&b, &a);
		entry = (s_session_entry_view *)level_find_multiplayer_map(a);
		if (entry)
		{
			long index = *(long *)(data + 0x44);

			if (index >= 1 && index <= 9)
			{
				long count = entry->counts[index];

				if (count > 1)
				{
					return count;
				}
			}
		}
	}
	return 1;
}

// @retail 0x251188
bool session_state_text_is_pulsing(long value)
{
	bool result = false;

	switch (value)
	{
	case 2:
	case 5:
	case 6:
	case 7:
	case 11:
	case 12:
	case 13:
	case 15:
	case 16:
	case 17:
	case 18:
	case 19:
	case 20:
	case 21:
	case 22:
	case 25:
		result = true;
		break;
	}
	return result;
}

/* This warning explains why a player with guests still signed in cannot sign out. */
// @retail 0x2512d3
void session_lobby_warn_guests_signed_in(long controller)
{
	dialog_ok_show(3, 0x88, 4, (word)(1 << controller), 0, 0);
}

// The leader can cancel the countdown. Other players can delay it by setting it back to ten seconds.
// @retail 0x25122f
void session_lobby_stop_countdown(long controller)
{
	session_party_machine_count();
	session_lobby_interrupt_countdown(controller, 10);
}

// The sign-out callback interrupts the countdown regardless of the reported sign-in state.
// @retail 0x2512ec
void __stdcall session_lobby_sign_out_done(long player, bool signed_in)
{
	session_lobby_stop_countdown(player);
}

// @retail 0x25132e
bool __stdcall session_lobby_leave_confirmed(long controller)
{
	session_lobby_stop_countdown(controller);
	session_lobby_begin_leave(controller);
	return true;
}

// With one other machine in the party, the leader tries to hand over to the first remote player.
// The local machine leaves even if the transfer fails.
// @retail 0x251345
bool __stdcall session_lobby_leader_leave_confirmed(long controller)
{
	session_lobby_stop_countdown(controller);
	session_party_transfer_leadership(NONE);
	session_lobby_begin_leave(controller);
	return true;
}

// Removing the last local player who is not a guest leaves the session for the whole machine.
// Otherwise only the selected profile signs out.
// @retail 0x251242
void session_lobby_remove_controller(long controller)
{
	if (player_slot_count_signed_in_non_guests() == 1 && !player_slot_is_guest(controller))
	{
		session_lobby_begin_leave(controller);
	}
	else
	{
		s_player_slot_profile *profile = player_slot_profile_get(controller);

		profile->callback = session_lobby_sign_out_done;
		profile->sign_out();
	}
}

// A lone player confirms leaving the session. With other local players, the prompt is for sign-out.
// @retail 0x251284
void session_lobby_ask_to_leave(long controller)
{
	if (player_slot_count_active() == 1)
	{
		dialog_choice_show(3, 0x8b, 4, (1 << controller), session_lobby_leave_confirmed, 0, 0);
	}
	else
	{
		player_slot_profile_get(controller)->show_dialog(session_lobby_sign_out_done, 0x8b);
	}
}

// The leader chooses a successor when more than one other machine could take over.
// @retail 0x2512f8
void session_lobby_leader_ask_to_leave(long controller, bool choice)
{
	if (choice)
	{
		dialog_choice_show(3, 0x8b, 4, (1 << controller), session_lobby_leader_leave_confirmed, 0, 0);
	}
	else
	{
		window_manager_open_channel_3_screen((word)(1 << controller), (long)squad_leader_screen_load);
	}
}

// Guests can leave directly. The last local account may need to confirm leaving the party
// or pass leadership to another machine.
// @retail 0x2511b6
void session_lobby_back_pressed(long controller)
{
	long count = player_slot_count_signed_in_non_guests();
	long players = session_party_machine_count();

	if (player_slot_is_guest(controller))
	{
		session_lobby_remove_controller(controller);
	}
	else if (count == 1)
	{
		if (players > count)
		{
			if (network_session_manager_is_leader())
			{
				session_lobby_leader_ask_to_leave(controller, players == 2);
			}
			else
			{
				session_lobby_stop_countdown(controller);
				if (player_slot_count_guests(controller) > 0)
				{
					session_lobby_warn_guests_signed_in(controller);
				}
				else
				{
					session_lobby_ask_to_leave(controller);
				}
			}
		}
		else
		{
			session_lobby_remove_controller(controller);
		}
	}
	else if (player_slot_count_guests(controller) > 0)
	{
		session_lobby_warn_guests_signed_in(controller);
	}
	else
	{
		session_lobby_remove_controller(controller);
	}
}

struct s_session_player_view
{
	byte unknown00[0x48];
	byte flags;
};

// The low bit of the variant flags enables team selection in custom games.
// @retail 0x251364
long session_lobby_is_team_game(s_session_player_view *player)
{
	if (player && (player->flags & 1) && session_lobby_is_custom_game())
	{
		return 1;
	}
	return 0;
}

struct s_name_buffer;
bool __stdcall message_of_the_day_read(long mode, s_name_buffer *output);
void name_buffer_set(s_name_buffer *buffer, wchar_t const *name);
bool session_matchmaking_get_counts(long a, long b, long c);
long network_clock_elapsed(long time);

// The status shows how many players are needed to reach the minimum for a match.
// The screen checks for a new announcement every 15 seconds and keeps the last one if the read fails.
// @retail 0x251f8d
void matchmaking_screen_update_gathering(c_matchmaking_screen *screen)
{
    long maximum = 0;
    long player_count = 0;
    bool capacity;
    {
        long unused;
        capacity = session_matchmaking_get_counts((long)&player_count, (long)&unused, (long)&maximum);
    }
    c_label_widget_base *title = (c_label_widget_base *)screen->find_child(6, 2, false);
    c_label_widget_base *status = (c_label_widget_base *)screen->find_child(6, 5, false);
    c_label_widget_base *message = (c_label_widget_base *)screen->find_child(6, 7, false);
    if (title)
        title->widget_text_set_from_screen(screen->get_title());
    if (network_clock_elapsed(screen->message_refresh_time) > 15000)
    {
        screen->has_checked_message = false;
        screen->message_refresh_time = network_clock_now();
    }
    if (!screen->has_checked_message)
    {
        word buffer[0x100];
        buffer[0] = 0;
        if (message_of_the_day_read(1, (s_name_buffer *)buffer))
            name_buffer_set((s_name_buffer *)&screen->cached_announcement, (wchar_t const *)buffer);
        screen->has_checked_message = true;
    }
    if (message && (long)unicode_string_length_bounded((word *)&screen->cached_announcement) > 0)
        message->widget_get_text_buffer()->set_text((word *)&screen->cached_announcement);
    if (status)
    {
        if (capacity)
        {
            // The third count is the minimum number of players needed to start.
            long limit = maximum;
            if (player_count >= limit)
            {
                status->widget_text_set_from_screen(0x11000762);
                status->is_visible = true;
            }
            else
            {
                struct s_string_buffer
                {
                    word text[0x100];
                    void load(c_widget *screen, long handle) { screen->screen_get_string(handle, text); }
                } format;
                word buffer[0x100];
                buffer[0] = 0;
                format.text[0] = 0;
                format.load((c_widget *)screen, 0xe000761);
                unicode_string_format(buffer, format.text, limit - player_count);
                status->widget_get_text_buffer()->set_text(buffer);
                status->is_visible = true;
            }
        }
        else
            status->is_visible = false;
    }
}

// Panes 0 through 3 follow matchmaking progress. In stage 7 the screen stays on pane 2
// until the match countdown starts, then switches to the game details on pane 3.
// @retail 0x25142f
long matchmaking_screen_get_pane(void)
{
	long result = 0;

	switch (session_matchmaking_get_stage())
	{
	case 4:
		result = 1;
		break;
	case 6:
		result = 2;
		break;
	case 7:
		result = (network_session_manager_get_value49ac() != NONE) + 2;
		break;
	case 8:
		result = 3;
		break;
	}
	return result;
}

bool session_matchmaking_get_counts(long a, long b, long c);
long session_party_player_count(void);
long session_match_player_count(void);
bool session_hopper_has_party_limits(void);
bool session_hopper_has_teams(void);
bool session_party_has_player(long player_index);
bool session_match_has_player(long player_index);
byte *session_party_get_player_properties(long player_index);
byte *session_match_get_player_properties(long player_index);
void list_assign_initial_records(c_widget *widget);
void widget_item_set_value_range(long value, s_widget_item *item);
void widget_item_set_range(s_widget_item *item, short value);
long ui_definition_find_range(long value);
void widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count);

struct s_matchmaking_player
{
	byte unknown00[0x40];
	dword appearance[4];
	byte group_name[0x7c - 0x50];
	char team;
	byte unknown7d;
	char hopper_level;
	byte unknown7f[0x81 - 0x7f];
	char color_icon_frame;
};

/* Values 0 through 15 identify players. A value of 16 shows an open slot and NONE leaves a blank row. */
struct s_matchmaking_datum
{
	short salt;
	short player;
};

word *unicode_string_append(word *destination, const word *source, long maximum_count);
s_screen_definition *screen_get_definition(c_ui_screen *screen);
void localized_text_copy(long tag_index, long string_handle, word *buffer);

/* The first player on each team supplies its name. The screen supplies the separator between names. */
// @retail 0x251c91
void matchmaking_append_team_names(c_ui_screen *screen, word *buffer)
{
	word separator[0x100];
	bool team_listed[16] = { false };
	bool first = true;

	separator[0] = 0;
	localized_text_copy(screen_get_definition(screen)->string_list_index, 0x6000442, separator);
	for (long i = 0; i < 16; i++)
	{
		if (session_match_has_player(i))
		{
			s_matchmaking_player *player = (s_matchmaking_player *)session_match_get_player_properties(i);

			if (!team_listed[player->team])
			{
				if (first)
				{
					unicode_string_append(buffer, (word const *)player->group_name, 0x100);
					first = false;
				}
				else
				{
					unicode_string_append(buffer, (word const *)L" ", 0x100);
					buffer[0xff] = 0;
					unicode_string_append(buffer, separator, 0x100);
					buffer[0xff] = 0;
					unicode_string_append(buffer, (word const *)L" ", 0x100);
					buffer[0xff] = 0;
					unicode_string_append(buffer, (word const *)player->group_name, 0x100);
				}
				buffer[0xff] = 0;
				team_listed[player->team] = true;
			}
		}
	}
}

/* Players appear in team order with the highest hopper levels first within each team. */
// @retail 0x251384
int __cdecl matchmaking_compare_team_and_value(void const *a, void const *b)
{
	s_matchmaking_player *player_a = (s_matchmaking_player *)session_match_get_player_properties(*(long const *)a);
	s_matchmaking_player *player_b = (s_matchmaking_player *)session_match_get_player_properties(*(long const *)b);

	if (player_a->team > player_b->team)
	{
		return 1;
	}
	if (player_a->team < player_b->team)
	{
		return -1;
	}
	if (player_a->hopper_level < player_b->hopper_level)
	{
		return 1;
	}
	return player_a->hopper_level > player_b->hopper_level ? -1 : 0;
}

// @retail 0x2513c9
int __cdecl matchmaking_compare_team(void const *a, void const *b)
{
	s_matchmaking_player *player_a = (s_matchmaking_player *)session_match_get_player_properties(*(long const *)a);
	s_matchmaking_player *player_b = (s_matchmaking_player *)session_match_get_player_properties(*(long const *)b);

	if (player_a->team > player_b->team)
	{
		return 1;
	}
	return player_a->team < player_b->team ? -1 : 0;
}

/* The highest hopper levels appear first. */
// @retail 0x2513fc
int __cdecl matchmaking_compare_value(void const *a, void const *b)
{
	s_matchmaking_player *player_a = (s_matchmaking_player *)session_match_get_player_properties(*(long const *)a);
	s_matchmaking_player *player_b = (s_matchmaking_player *)session_match_get_player_properties(*(long const *)b);

	if (player_a->hopper_level < player_b->hopper_level)
	{
		return 1;
	}
	return player_a->hopper_level > player_b->hopper_level ? -1 : 0;
}

/* The caller can also request the current player count. A zero capacity means the counts are unavailable. */
static __forceinline long matchmaking_maximum_player_count(long *players)
{
	long maximum = 0;

	return session_matchmaking_get_counts((long)players, (long)&maximum, 0) ? maximum : 0;
}

/* The pane and party limits determine whether the list shows the party or the whole match.
   The final pane can sort the match roster by team, hopper level or both. */
// @retail 0x2514fd
void c_matchmaking_list::v3()
{
	long player_count = 0;
	long index_count = 0;
	long indices[16];
	long item_count;
	long mode = matchmaking_screen_get_pane();
	bool teams = session_hopper_has_party_limits();
	bool values = session_hopper_has_teams();
	long i;

	if (mode != 3 && (mode < 1 || teams))
	{
		long count = session_party_player_count();
		long maximum = matchmaking_maximum_player_count(&player_count);

		item_count = count;
		if (count <= maximum)
		{
			item_count = maximum;
		}

		for (i = 0; i < 16; i++)
		{
			if (session_party_has_player(i))
			{
				indices[index_count++] = i;
			}
		}
		for (i = index_count; i < 16; i++)
			indices[i] = NONE;
	}
	else
	{
		player_count = session_match_player_count();
		for (i = 0; i < 16; i++)
		{
			if (session_match_has_player(i))
			{
				indices[index_count++] = i;
			}
		}
		for (i = index_count; i < 16; i++)
			indices[i] = NONE;
		if (mode == 1)
		{
			long maximum = matchmaking_maximum_player_count(NULL);

			if (player_count > maximum)
			{
				item_count = player_count;
			}
			else
			{
				item_count = maximum;
			}
		}
		else
		{
			item_count = player_count;
			if (mode == 3)
			{
				if (teams && values)
				{
					qsort(indices, index_count, sizeof(long), matchmaking_compare_team_and_value);
				}
				else if (values)
				{
					qsort(indices, index_count, sizeof(long), matchmaking_compare_team);
				}
				else if (teams)
				{
					qsort(indices, index_count, sizeof(long), matchmaking_compare_value);
				}
			}
		}
	}
	// After the named players, open slots fill the gap up to the match count. The rest stay blank.
	record_pool_release_all(data);
	for (i = 0; i < item_count; i++)
	{
		long datum_index = record_pool_allocate(data);

		if (datum_index != NONE)
		{
			s_matchmaking_datum *datums = (s_matchmaking_datum *)data->data;

			if (i < index_count)
			{
				datums[datum_index & 0xffff].player = (short)indices[i];
			}
			else if (i >= player_count)
			{
				datums[datum_index & 0xffff].player = NONE;
			}
			else
			{
				datums[datum_index & 0xffff].player = 16;
			}
		}
	}
	list_assign_initial_records((c_widget *)this);
	((c_widget *)this)->c_widget::v11();
}

// @retail 0x251703
void show_open_slot(c_matchmaking_list *list, c_ui_widget *item)
{
	c_matchmaking_list **list_reference = &list;

	c_label_widget_base *text = (c_label_widget_base *)item->find_child(6, 0, false);
	c_ui_widget *bitmap = item->find_child(10, 0, false)->find_child(8, 1, false);

	bitmap_widget_set_frame((s_picture_widget_view *)bitmap, 1);
	text->is_visible = true;
	text->widget_text_set_from_screen(0xe00075e);
	player_list_item_hide_voice_icon(item);
	s_widget_item definition;
	definition.shows_placeholder = true;
	definition.flags = 0x20;
	widget_item_set_value_range(NONE, &definition);
	widget_populate_item_groups(&definition, item, 1);
}

// @retail 0x251778
void show_empty_slot(c_matchmaking_list *list, c_ui_widget *item)
{
	c_matchmaking_list **list_reference = &list;
	c_ui_widget *text = item->find_child(6, 0, false);
	c_ui_widget *bitmap = item->find_child(10, 0, false)->find_child(8, 1, false);

	bitmap_widget_set_frame((s_picture_widget_view *)bitmap, 0);
	text->is_visible = false;
	player_list_item_hide_voice_icon(item);
	s_widget_item definition;
	definition.shows_placeholder = true;
	definition.flags = 0x20;
	widget_item_set_value_range(NONE, &definition);
	widget_populate_item_groups(&definition, item, 1);
}

/* The name and emblem come from the roster the list used. If the player has left, the row goes blank.
   Team colors appear during the match countdown in team games. */
// @retail 0x2517e2
void show_player(c_matchmaking_list *list, c_ui_widget *item, long player_index)
{
	c_matchmaking_list **list_reference = &list;
	c_ui_widget *text = item->find_child(6, 0, false);
	c_ui_widget *models = item->find_child(10, 0, false);
	c_ui_widget *bitmap1 = models->find_child(8, 1, false);
	c_ui_widget *bitmap2 = models->find_child(8, 2, false);
	c_ui_widget *bitmap3 = models->find_child(8, 3, false);
	long mode = matchmaking_screen_get_pane();
	s_matchmaking_player *player;

	text->is_visible = false;
	bitmap1->is_visible = false;
	bitmap3->is_visible = false;
	bitmap2->is_visible = true;
	if (mode != 3 && (mode < 1 || session_hopper_has_party_limits()))
	{
		if (!session_party_has_player(player_index))
		{
			goto empty;
		}
		player = (s_matchmaking_player *)session_party_get_player_properties(player_index);
	}
	else
	{
		if (!session_match_has_player(player_index))
		{
			goto empty;
		}
		player = (s_matchmaking_player *)session_match_get_player_properties(player_index);
	}
	if (player)
	{
		s_widget_item definition;

		definition.flags = 0;
		if (session_hopper_has_party_limits())
		{
			widget_item_set_value_range(player->hopper_level, &definition);
		}
		else
		{
			widget_item_set_range(&definition, (short)ui_definition_find_range(NONE));
		}
		memcpy(definition.appearance, player->appearance, sizeof(definition.appearance));
		definition.flags |= 2;
		definition.display_text = (long)player;
		definition.flags |= 1;
		definition.color_icon_frame = player->color_icon_frame;
		definition.flags |= 0x100;
		if (network_session_manager_get_value49ac() != NONE && session_hopper_has_teams())
		{
			char team = player->team;

			if (team >= 0 && team < 8)
			{
				definition.team_index = team;
				definition.flags |= 4;
				definition.uses_default_colors = false;
				definition.flags |= 0x80;
			}
			else if (team == NONE)
			{
				definition.team_index = NONE;
				definition.flags |= 4;
				definition.uses_default_colors = true;
				definition.flags |= 0x80;
			}
		}
build:
		widget_populate_item_groups(&definition, item, 1);
		player_list_item_show_voice_icon(item, player_index);
		return;
	}
empty:
	show_empty_slot(list, item);
}

// Each row shows a player, an open slot (16) or a blank slot (NONE).
// @retail 0x2516b3
void c_matchmaking_list::v20(c_ui_widget *item, long unused)
{
	long datum_index = widget_item(item)->datum_index;

	if (datum_index != NONE)
	{
		long player = ((s_matchmaking_datum *)data->data)[datum_index & 0xffff].player;

		if (player >= 0 && player < 16)
		{
			show_player(this, item, player);
		}
		else if (player == 16)
		{
			show_open_slot(this, item);
		}
		else if (player == NONE)
		{
			show_empty_slot(this, item);
		}
	}
}

long network_clock_elapsed(long time);
long session_party_local_player_count(void);
void network_session_manager_request_mode_acknowledge(void);
void session_party_return_to_lobby(void);

/* Stages 6 and 7 share a title even though the countdown can change the pane. */
// @retail 0x251bff
long c_matchmaking_screen::get_title()
{
	switch (matchmaking_stage)
	{
	case 0:
		return 0x1400043a;
	case 1:
		return 0x1200043b;
	case 2:
		return 0x1300043c;
	case 3:
		return 0x1300043d;
	case 4:
		return 0xe00043e;
	case 5:
		return 0xc00043f;
	case 6:
		return 0xd000440;
	case 7:
		return 0xd000440;
	case 8:
		return 0x16000441;
	}
	return 0;
}

// @retail 0x251c68
void matchmaking_screen_update_title(c_matchmaking_screen *screen)
{
	c_label_widget_base *text = (c_label_widget_base *)screen->find_child(6, 2, false);

	if (text)
	{
		text->widget_text_set_from_screen(screen->get_title());
	}
}

/* Confirming the first choice returns the party to the lobby and suppresses the follow-up notice. */
// @retail 0x252150
bool __stdcall matchmaking_leave_confirmed(long controller)
{
	g_matchmaking_leave_confirmed = true;
	network_session_manager_request_mode_acknowledge();
	session_party_return_to_lobby();
	return true;
}

/* The leave prompt closes automatically when the search reaches pane 2 or 3. */
// @retail 0x252166
bool __stdcall matchmaking_leave_dialog_is_outdated(c_ui_screen *screen, long dialog_id)
{
	bool result = false;

	if (matchmaking_screen_get_pane() >= 2)
	{
		result = true;
	}
	return result;
}

/* Panes 2 and 3 each block the leave prompt for their first minute.
   Without a controller event the prompt goes to all signed-in players. */
// @retail 0x25217b
void matchmaking_screen_ask_to_leave(c_matchmaking_screen *screen, s_widget_event *event)
{
	bool show_dialog = matchmaking_screen_get_pane() < 2 || network_clock_elapsed(screen->pane_start_time) >= 60000;
	if (show_dialog)
	{
		long local_player_count = session_party_local_player_count();
		long dialog_id = (session_party_player_count() <= local_player_count) + 0x8c;
		long user_flags = event ? 1 << event->controller_index : (short)player_slots_signed_in_mask();

		dialog_choice_show(3, dialog_id, 4, user_flags, matchmaking_leave_confirmed, 0, matchmaking_leave_dialog_is_outdated);
	}
	else
	{
		ui_play_sound(2);
	}
}

// B and Back request confirmation to leave. Panes 2 and 3 also ignore the Y button.
// @retail 0x251afa
bool c_matchmaking_screen::v10(s_widget_event *event)
{
	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 13:
			matchmaking_screen_ask_to_leave(this, event);
			return true;
		case 3:
			if (matchmaking_screen_get_pane() >= 2)
			{
				return true;
			}
			break;
		}
	}
	return c_ui_screen::v10(event);
}

long window_manager_is_current_screen(long channel, long index, long screen_id);
void window_manager_close_screen(long channel, long index, long screen_id);
bool session_lobby_is_starting(void);
long player_slot_get_team(long index);
long player_slot_iterate_next(long value);
long session_party_find_controller_player(long value);
void player_slot_send_session_record(long index);

struct s_player_slot_team_view
{
	byte unknown000[0x1fc];
	long team;
	byte unknown200[0xc70 - 0x200];
};

/* The game type at offset 0x44 selects the icon. Unrecognized types use frame 10. */
// @retail 0x250a43
void game_variant_show_type_icon(byte *data, c_ui_widget *bitmap)
{
	short index;

	switch (*(long *)(data + 0x44))
	{
	case 1:
		index = 6;
		break;
	case 2:
		index = 0;
		break;
	case 3:
		index = 3;
		break;
	case 4:
		index = 1;
		break;
	case 7:
		index = 4;
		break;
	case 8:
		index = 8;
		break;
	case 9:
		index = 7;
		break;
	default:
		index = 10;
		break;
	}
	if (bitmap)
	{
		bitmap_widget_set_frame((s_picture_widget_view *)bitmap, index);
		bitmap->is_visible = true;
	}
}

/* As the game starts, the lobby closes the profile, account and passcode screens in channel 3.
   The sound plays only once while a screen is closing. */
// @retail 0x250eb7
void c_session_lobby_screen::close_settings_screens()
{
	if (session_lobby_is_starting() && ((byte)window_manager_is_current_screen(3, 4, 10) || (byte)window_manager_is_current_screen(3, 4, 0x14) || (byte)window_manager_is_current_screen(3, 4, 0x15)))
	{
		if (!closed_settings_screens)
		{
			window_manager_close_screen(3, 4, 10);
			window_manager_close_screen(3, 4, 0x14);
			window_manager_close_screen(3, 4, 0x15);
			ui_play_sound(2);
			closed_settings_screens = true;
		}
	}
	else
	{
		closed_settings_screens = false;
	}
}

// Opening the team selector copies the player's current team. Confirming sends the choice to the party.
// Cancelling bypasses this function and discards the choice.
// @retail 0x250cda
void c_session_lobby_screen::set_team_choice_open(long index, bool update)
{
	byte *data = network_session_interface_get_data_4db0();

	if (update)
	{
		if ((byte)session_lobby_is_team_game((s_session_player_view *)data))
		{
			long player = session_party_find_controller_player(index);

			if (player != NONE)
			{
				teams[index].team = ((s_matchmaking_player *)session_party_get_player_properties(player))->team;
				teams[index].valid = true;
			}
			else
			{
				teams[index].team = NONE;
				teams[index].valid = false;
			}
		}
	}
	else
	{
		teams[index].valid = false;
		if ((byte)session_lobby_is_team_game((s_session_player_view *)data))
		{
			((s_player_slot_team_view *)g_player_slots)[index].team = teams[index].team;
			player_slot_send_session_record(index);
		}
	}
}

long session_lobby_get_maximum_teams(void);

struct s_session_flags_view
{
	byte unknown00[0x48];
	dword has_teams : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword flag3 : 1;
	dword flag4 : 1;
	dword allows_no_team : 1;
};

/* The selector wraps at the map's team limit. If the variant allows players without a team,
   NONE comes just before the first team. */
// @retail 0x250d5c
void c_session_lobby_screen::change_team(long index, long delta)
{
	if (teams[index].valid)
	{
		short *team = &teams[index].team;
		long value = *team + delta;
		long count = session_lobby_get_maximum_teams();
		s_session_flags_view *data = (s_session_flags_view *)network_session_interface_get_data_4db0();
		long minimum = 0;

		if (data && TEST_FIELD_BIT(data->allows_no_team))
		{
			minimum = NONE;
		}
		if (value < minimum)
		{
			value = count - 1;
		}
		else if (value >= count)
		{
			value = minimum;
		}
		*team = (short)value;
	}
}

// When team play changes, the lobby closes the selectors and fits saved choices to the new team count.
// A team game uses eight teams unless the variant specifies a count.
// @retail 0x250f3a
void c_session_lobby_screen::reset_teams_on_game_change(byte *data)
{
	if (was_team_game != (byte)session_lobby_is_team_game((s_session_player_view *)data))
	{
		long index = 0;

		do
		{
			long team_count = 1;

			if (data && (((s_session_player_view *)data)->flags & 1))
			{
				team_count = 8;
				if (*(long *)(data + 0xb4))
				{
					team_count = *(long *)(data + 0xb4);
				}
			}
			teams[index].team = (short)(player_slot_get_team(index) % team_count);
			set_team_choice_open(index, false);
			index = player_slot_iterate_next(index);
		}
		while (index != NONE);
	}
	was_team_game = (byte)session_lobby_is_team_game((s_session_player_view *)data);
}

long network_session_manager_get_value49f8(void);
void network_session_manager_set_value49f8(long value);
bool network_session_manager_is_leader(void);
#if !GAME_BUILD // In the PC game, globals.h maps this clock to the window manager's time field.
extern dword g_window_manager_time_ms;
#endif

/* The lobby shows the status once. After three seconds the leader clears the shared status,
   even if a confirmed departure suppressed the dialog. */
// @retail 0x250804
void c_session_lobby_screen::show_session_state()
{
	long state = network_session_manager_get_value49f8();
	dword shown_time = state_shown_time;

	if (!shown_time)
	{
		long dialog;

		switch (state)
		{
		case 0:
		case 2:
		case 3:
			dialog = NONE;
			break;
		case 4:
			dialog = 0xad;
			break;
		case 5:
			dialog = 0xac;
			break;
		case 6:
		case 14:
		case 19:
			dialog = 0xae;
			break;
		default:
			dialog = 0xab;
			break;
		}
		if (dialog != NONE)
		{
			if (dialog != 0xad || !g_matchmaking_leave_confirmed)
			{
				dialog_ok_show(3, dialog, 4, user_flags, 0, 0);
			}
			state_shown_time = g_window_manager_time_ms;
		}
	}
	else if (network_session_manager_is_leader() && state && g_window_manager_time_ms - shown_time >= 3000)
	{
		network_session_manager_set_value49f8(0);
	}
}

long session_lobby_countdown_seconds(void);
long session_lobby_get_status(real *progress);
bool session_lobby_advance_countdown(long controller, long countdown, long minimum);

/* The countdown sounds once at each change from three seconds down to zero.
   Outside lobby states 4, 9 and 10, the leader tries to stop it through the first local session user. */
// @retail 0x250a8b
void c_session_lobby_screen::update_countdown(bool signed_in_needed)
{
	if (session_lobby_is_starting())
	{
		long previous_stage = countdown_stage;

		countdown_stage = session_lobby_countdown_seconds();
		if (countdown_stage >= 0 && countdown_stage <= 3 && countdown_stage != previous_stage)
		{
			ui_play_sound(10);
			if (countdown_stage == 3)
			{
				countdown_time = g_window_manager_time_ms;
			}
		}
	}
	else
	{
		countdown_stage = NONE;
	}
	if (signed_in_needed)
	{
		long state = session_lobby_get_status(NULL);

		if (state != 4 && (state <= 8 || state > 10))
		{
			for (long controller = 0; controller != NONE; controller = player_slot_iterate_next(controller))
			{
				if (((s_player_slot_view_04 *)g_player_slots)[controller].session_user_index != NONE)
				{
					session_lobby_stop_countdown(controller);
					break;
				}
			}
		}
	}
}

/* The countdown starts at ten seconds. Each further press cuts off one second until three remain.
   Only a failed start plays the error sound. */
// @retail 0x25106c
void session_lobby_start_countdown(long controller)
{
	if (session_lobby_is_starting())
	{
		session_party_machine_count();
		session_lobby_advance_countdown(controller, 10, 3);
	}
	else
	{
		session_party_machine_count();
		if (!session_lobby_advance_countdown(controller, 10, 3))
		{
			ui_play_sound(2);
		}
	}
}

bool network_session_manager_session_unready(void);
bool network_session_interface_local_machine_is_host(void);
c_ui_screen *__stdcall squad_settings_screen_load(s_screen_parameters *parameters);

// The leader must also host the session to start a game or open settings.
// Opening settings interrupts the countdown and tells the other players the leader is editing.
// @retail 0x250fb3
void c_session_lobby_screen::handle_lobby_choice(s_controller_reference **controller, long *item)
{
	/* Taking the controller's address matches the original's code. */
	s_controller_reference ***controller_reference = &controller;
	long player = (*controller)->controller_index;
	if (TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_player_slots)[player].signed_in) && network_session_manager_is_leader())
	{
		if (teams[player].valid)
			set_team_choice_open(player, false);
		if (network_session_interface_local_machine_is_host())
		{
			switch ((short)*item)
			{
			case 0:
				if (session_lobby_get_status(NULL) == 9)
					session_lobby_start_countdown((*controller)->controller_index);
				break;
			case 1:
			{
				s_screen_parameters parameters;
				parameters.field_c = 0;
				session_leader_set_editing(1);
				session_lobby_stop_countdown((*controller)->controller_index);
				screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)squad_settings_screen_load);
				parameters.load(&parameters);
				break;
			}
			}
		}
	}
}

bool window_manager_channel_in_use(long channel);
long session_party_free_slots(void);
long session_lobby_get_menu_state(void);
void player_slot_open_profile_screen(long controller, bool flag);

// B or Back cancels a pending team choice before it can stop the countdown or leave the lobby.
// In menu state 3, A or Start on a free controller opens sign-in if the party has room
// and the game is not starting.
// @retail 0x250b1e
bool c_session_lobby_screen::v10(s_widget_event *event)
{
	bool result = false;

	if (!network_session_manager_session_unready() || window_manager_channel_in_use(1))
	{
		result = true;
		goto done;
	}
	else
	{
		long controller = event->controller_index;

		if (TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_player_slots)[controller].signed_in))
		{
			switch (event->type)
			{
			case 2:
				if (teams[controller].valid)
				{
					change_team(controller, NONE);
					result = true;
				}
				break;
			case 4:
				if (teams[controller].valid)
				{
					change_team(controller, 1);
					result = true;
				}
				break;
			case 5:
				switch (event->param)
				{
				case 0:
				case 0xc:
					if (teams[controller].valid)
					{
						set_team_choice_open(controller, false);
						result = true;
					}
					else if (session_lobby_is_starting())
					{
						session_lobby_start_countdown(event->controller_index);
					}
					break;
				case 1:
				case 0xd:
					if (teams[controller].valid)
					{
						teams[event->controller_index].valid = false;
						teams[event->controller_index].team = NONE;
					}
					else if (network_session_manager_is_leader() && session_lobby_is_starting())
					{
						session_lobby_stop_countdown(event->controller_index);
					}
					else
					{
						session_lobby_back_pressed(event->controller_index);
					}
					result = true;
					break;
				case 2:
					if (teams[controller].valid)
					{
						result = true;
						set_team_choice_open(controller, false);
					}
					else
					{
						if (session_lobby_is_starting())
						{
							session_party_machine_count();
							if (session_lobby_interrupt_countdown(event->controller_index, 10))
							{
								result = true;
								break;
							}
						}
						set_team_choice_open(event->controller_index, true);
						result = true;
					}
					break;
				case 5:
					postgame_lobby_show_last_game_results(controller);
					break;
				}
				break;
			}
		}
		else
		{
			if (event->type == 5 && (event->param == 0 || event->param == 0xc))
			{
				if (session_party_free_slots() > 0 && !session_lobby_is_starting() && session_lobby_get_menu_state() == 3)
				{
					bool online = online_is_logged_on();

					player_slot_open_profile_screen(event->controller_index, online);
				}
				else
				{
					ui_play_sound(2);
				}
			}
			result = true;
		}
	}
	if (!result)
	{
		result = c_ui_screen::v10(event);
	}
done:
	return result;
}

short network_session_interface_get_value_5dd0(void);
bool session_lobby_is_matchmaking(void);
bool session_lobby_is_campaign(void);
bool session_network_is_xbox_live(void);
struct s_entry_b;
s_entry_b *level_find_campaign_definition(long key);
struct s_bitmap_element;
struct s_bitmap_element *bitmap_tag_get_bitmap(long group_index, short bitmap_index);
void bitmap_widget_set_bitmap(s_picture_widget_view *widget, s_bitmap_element *bitmap);
void bitmap_widget_set_screen_bitmap(long index, s_picture_widget_view *widget, long bitmap_index);
void widget_text_show_block_string(long block_index, long index, c_label_widget_base *widget);

/* Campaign and multiplayer map entries store their preview images at different offsets. */
struct s_session_entry_b_view
{
	byte unknown00[0xc];
	long s_bitmap_tag;
};

struct s_session_entry_c_view
{
	byte unknown00[8];
	long s_bitmap_tag;
};

/* The campaign lobby shows the selected difficulty and offers results if the last game has players. */
// @retail 0x2503c0
void session_lobby_screen_update_campaign_info(c_ui_widget *screen)
{
	c_ui_widget *text = screen->find_child(6, 0x2a, false);
	c_ui_widget *bitmap = screen->find_child(8, 4, false);

	if (text)
	{
		text->is_visible = g_postgame_player_count > 0;
	}
	if (bitmap)
	{
		long index;

		switch (network_session_interface_get_value_5dd0())
		{
		case 0:
			index = 0;
			break;
		case 1:
			index = 1;
			break;
		case 2:
			index = 2;
			break;
		case 3:
			index = 3;
			break;
		default:
			return;
		}
		bitmap_widget_set_screen_bitmap(0, (s_picture_widget_view *)bitmap, index);
	}
}

/* Bitmap 2 shows the campaign or multiplayer map. Matchmaking clears it while the lobby waits. */
// @retail 0x250332
void session_lobby_screen_update_map_image(c_ui_widget *screen)
{
	if (session_lobby_is_matchmaking())
	{
		c_ui_widget *bitmap = screen->find_child(8, 2, false);

		if (bitmap)
		{
			bitmap_widget_set_bitmap((s_picture_widget_view *)bitmap, 0);
		}
	}
	else
	{
		long a;
		long b;

		if (session_lobby_get_map(&b, &a))
		{
			long s_bitmap_tag;
			c_ui_widget *bitmap;

			if (session_lobby_is_campaign())
			{
				s_session_entry_b_view *entry = (s_session_entry_b_view *)level_find_campaign_definition(a);

				if (!entry)
				{
					return;
				}
				s_bitmap_tag = entry->s_bitmap_tag;
			}
			else
			{
				s_session_entry_c_view *entry = (s_session_entry_c_view *)level_find_multiplayer_map(a);

				if (!entry)
				{
					return;
				}
				s_bitmap_tag = entry->s_bitmap_tag;
			}
			bitmap = screen->find_child(8, 2, false);
			if (bitmap)
			{
				bitmap_widget_set_bitmap((s_picture_widget_view *)bitmap, bitmap_tag_get_bitmap(s_bitmap_tag, 0));
			}
		}
	}
}

/* An online party on one machine sees a hint chosen by its privacy setting and lobby mode. */
// @retail 0x2508a8
void c_session_lobby_screen::update_alone_hint_text()
{
	long index;

	switch (mode)
	{
	case 0:
		index = 0x30;
		break;
	case 1:
		index = 0x2b;
		break;
	case 2:
		index = 0x31;
		break;
	default:
		return;
	}

	c_label_widget_base *text = (c_label_widget_base *)find_text((short)index);
	if (text)
	{
		bool show = session_network_is_xbox_live() && session_party_machine_count() <= 1;

		text->is_visible = show;
		if (show)
		{
			long state = session_lobby_get_privacy();
			if (state == 2)
				widget_text_show_block_string(1, 0, text);
			else if (state == 1)
				widget_text_show_block_string(1, 1, text);
			else if (session_lobby_get_mode() != 6)
				widget_text_show_block_string(1, 2, text);
			else
				widget_text_show_block_string(1, 3, text);
		}
	}
}

struct s_player_widget_items
{
	s_widget_item items[16];

	s_player_widget_items();
};

// @retail 0x2507c3
s_player_widget_items::s_player_widget_items()
{
}

/* Each lobby slot has two labels and two images. The campaign layout shifts the labels. */
static __forceinline void lobby_slot_widget_indices(short mode, long slot, short *text_a, short *text_b, short *bitmap_a, short *bitmap_b)
{
	switch (mode)
	{
	case 1:
		*text_a = slot + 0x18;
		*text_b = slot + 8;
		*bitmap_a = slot + 5;
		*bitmap_b = slot + 0x15;
		break;
	case 0:
		*text_a = slot + 0x1d;
		*text_b = slot + 0xd;
		*bitmap_a = slot + 5;
		*bitmap_b = slot + 0x15;
		break;
	case 2:
		*text_a = slot + 0x1d;
		*text_b = slot + 0xd;
		*bitmap_a = slot + 5;
		*bitmap_b = slot + 0x15;
		break;
	default:
		*text_a = NONE;
		*text_b = NONE;
		*bitmap_a = NONE;
		*bitmap_b = NONE;
		break;
	}
}

/* The result is one of four controller slots for a local player or NONE for a remote player. */
static __forceinline long local_player_find(long const *local_list, long player)
{
	for (long i = 0; i < 4; i++)
	{
		if (player == local_list[i])
		{
			return i;
		}
	}
	return NONE;
}

/* A local player's pending team choice overrides the party's team and adds a team name to the row.
   The lobby hides all unused slots, including their voice icons. */
// @retail 0x25042d
void session_lobby_screen_update_player_list(c_session_lobby_screen *screen, long valid, s_session_flags_view *session, long *players, long *local_list, long count)
{
	long shown_count = count;
	// Campaign rows use the player's appearance even when the variant has team colors.
	bool in_matchmaking = session_lobby_is_campaign();
	short bitmap_b;

	if (valid != NONE)
	{
		s_player_widget_items list;

		for (long i = 0; i < count; i++)
		{
			s_widget_item *item = &list.items[i];
			s_matchmaking_player *player = (s_matchmaking_player *)session_party_get_player_properties(players[i]);
			long local;

			item->flags = 0;
			item->display_text = (long)player;
			item->flags |= 1;
			widget_item_set_value_range(player->hopper_level, item);
			memcpy(item->appearance, player->appearance, sizeof(item->appearance));
			item->flags |= 2;
			item->color_icon_frame = player->color_icon_frame;
			item->flags |= 0x100;
			if (!session_lobby_is_matchmaking() && !in_matchmaking && session && TEST_FIELD_BIT(session->has_teams))
			{
				char team = player->team;

				if (team >= 0 && team < 8)
				{
					item->team_index = team;
					item->uses_default_colors = false;
					item->flags |= 0x84;
				}
				else if (team == NONE)
				{
					item->team_index = NONE;
					item->uses_default_colors = true;
					item->flags |= 0x84;
				}
			}
			for (local = 0; local < 4; local++)
			{
				if (players[i] == local_list[local])
				{
					if (screen->teams[local].valid)
					{
						short team = screen->teams[local].team;
						long name;

						item->team_index = team;
						item->uses_default_colors = team == NONE;
						item->flags |= 0x84;
						switch (team)
						{
						case 0:
							name = 0x500020e;
							break;
						case 1:
							name = 0x500020f;
							break;
						case 2:
							name = 0x5000210;
							break;
						case 3:
							name = 0x5000211;
							break;
						case 4:
							name = 0x5000212;
							break;
						case 5:
							name = 0x5000213;
							break;
						case 6:
							name = 0x5000214;
							break;
						case 7:
							name = 0x5000215;
							break;
						case NONE:
							name = 0x90001c6;
							break;
						default:
							name = 0;
							break;
						}
						item->text_string_id = name;
						item->flags |= 8;
					}
					break;
				}
			}
		}
		widget_populate_item_groups(list.items, screen, count);
	}
	else
	{
		widget_populate_item_groups(NULL, screen, 0);
		shown_count = 0;
	}

	for (long i = 0; i < shown_count; i++)
	{
		s_matchmaking_player *player = (s_matchmaking_player *)session_party_get_player_properties(players[i]);
		short text_a;
		short text_b;
		short bitmap_a;
		long team_index = NONE;
		bool no_team = false;
		color3f colors[4];
		long local;
		c_ui_widget *bitmap;

		local = local_player_find(local_list, players[i]);
		lobby_slot_widget_indices(screen->mode, i, &text_a, &text_b, &bitmap_a, &bitmap_b);
		if (!in_matchmaking && session && TEST_FIELD_BIT(session->has_teams))
		{
			char team = player->team;

			if (team >= 0 && team < 8)
			{
				team_index = team;
				no_team = team_index == NONE;
			}
		}
		player_get_appearance_colors(team_index, no_team, (s_player_appearance const *)player->appearance, colors);
		bitmap = screen->find_text(text_a);
		if (bitmap)
		{
			bitmap->is_visible = false;
		}
		bitmap = screen->find_text(text_b);
		if (bitmap)
		{
			bitmap->is_visible = false;
		}
		bitmap = screen->find_bitmap(bitmap_a);
		if (bitmap)
		{
			bitmap->is_visible = false;
		}
		bitmap = screen->find_bitmap(bitmap_b);
		if (bitmap)
		{
			short state;

			if (voice_port_flag0_only(players[i]))
			{
				state = !voice_player_is_speaking(players[i]);
			}
			else
			{
				state = 2;
			}
			bitmap_widget_set_frame((s_picture_widget_view *)bitmap, state);
			bitmap->is_visible = true;
		}
	}
	for (long j = shown_count; j < 0x10; j++)
	{
		short text_a;
		short text_b;
		short bitmap_a;

		lobby_slot_widget_indices(screen->mode, j, &text_a, &text_b, &bitmap_a, &bitmap_b);
		screen->set_child_value6e(6, text_a, false);
		screen->set_child_value6e(6, text_b, false);
		screen->set_child_value6e(8, bitmap_a, false);
		screen->set_child_value6e(8, bitmap_b, false);
		screen->set_child_value6e(9, (short)j, false);
	}
}

/* Bitmap 10 shows the selected multiplayer map on the final matchmaking pane. */
// @retail 0x2520ff
void matchmaking_screen_update_map_image(c_ui_widget *screen)
{
	long a;
	long b;

	if (session_lobby_get_map(&b, &a))
	{
		s_session_entry_c_view *entry = (s_session_entry_c_view *)level_find_multiplayer_map(a);

		if (entry)
		{
			long s_bitmap_tag = *(long const volatile *)&entry->s_bitmap_tag;
			c_ui_widget *bitmap = screen->find_child(8, 10, false);

			if (bitmap)
			{
				bitmap_widget_set_bitmap((s_picture_widget_view *)bitmap, bitmap_tag_get_bitmap(s_bitmap_tag, 0));
			}
		}
	}
}

void session_search_menu_close(void);

/* The first row and any results that disappeared during the search have no squad to preview. */
// @retail 0x2530a4
byte *network_squad_list_get_focused(c_squad_browser_list *list)
{
	byte *result = 0;
	long datum_index = list->get_focused_datum();

	if (datum_index != NONE)
	{
		s_network_squad_datum *datum = &((s_network_squad_datum *)list->data->data)[datum_index & 0xffff];

		if (!datum->create)
		{
			long index = datum->index;

			if (index != NONE && session_search_menu_has_result(index))
			{
				result = session_search_menu_get_description(index);
			}
		}
	}
	return result;
}

/* The row for creating a squad counts as an item even when no other machines have replied. */
// @retail 0x252b5e
bool network_squad_list_is_empty(c_squad_browser_list *list)
{
	return !list->data || !list->data->actual_count;
}

// Leaving the browser releases its share of the session search.
// @retail 0x253319
void c_network_squad_browser_screen::v2()
{
	if (is_search_open)
	{
		session_search_menu_close();
		is_search_open = false;
	}
	c_ui_widget::v2();
}

c_ui_screen *__stdcall signin_screen_load_system_link(s_screen_parameters *parameters);

// B or Back returns to the four-player sign-in screen, reopening it in system link mode if necessary.
// @retail 0x2536a6
bool c_network_squad_browser_screen::v10(s_widget_event *event)
{
	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 13:
			long channel = v20();
			long index = v21();

			if (!window_manager_return_to_screen(channel, index, 0x1e))
			{
				s_screen_parameters parameters;

				parameters.field_c = 0;
				screen_parameters_initialize((s_message *)&parameters, 7, 0, 1 << event->controller_index, channel, index, (long)signin_screen_load_system_link);
				parameters.load(&parameters);
			}
			return true;
		}
	}
	return c_ui_screen::v10(event);
}

void session_search_menu_open(bool flag);
s_record_pool *level_get_multiplayer_list();
struct s_entry_c;
s_entry_c *level_find_multiplayer_map(long key);
void ui_preload_bitmap_group(long tag_index);

/* Each item in the multiplayer map list supplies the key for looking up the map's preview image. */
struct s_map_item_view
{
	long unknown00;
	long key;
};

struct s_map_entry_view
{
	byte unknown00[8];
	long bitmap_tag_index;
};

// Opening the browser starts the search and preloads map previews for the list of multiplayer maps.
// @retail 0x25329b
void c_network_squad_browser_screen::v19()
{
	if (!is_search_open)
	{
		session_search_menu_open(alternate);
		is_search_open = true;
	}
	list.searching = true;
	set_user_flags(player_slots_signed_in_mask());

	s_list_item_iterator iterator;

	iterator.iterator.data = level_get_multiplayer_list();
	iterator.iterator.index = NONE;
	iterator.iterator.datum_index = NONE;
	while (list_item_iterator_next(&iterator))
	{
		s_map_entry_view *entry = (s_map_entry_view *)level_find_multiplayer_map(((s_map_item_view *)iterator.item)->key);

		if (entry && entry->bitmap_tag_index != NONE)
		{
			ui_preload_bitmap_group(entry->bitmap_tag_index);
		}
	}
	c_ui_screen::v19();
}

bool network_session_manager_session_unready(void);
bool network_session_manager_is_joining(void);
struct s_localized_name;
struct s_localized_short_name;
wchar_t *localized_name_get(s_localized_name *definition);
wchar_t *localized_short_name_get(s_localized_short_name *definition);

/* Each flag tells the row which player details the search supplied. */
PRIVATE inline void squad_item_set_name(s_widget_item *item, word const *name)
{
	item->flags |= 1;
	item->display_text = (long)name;
}

PRIVATE inline void squad_item_set_appearance(s_widget_item *item, dword const *appearance)
{
	item->flags |= 2;
	memcpy(item->appearance, appearance, sizeof(item->appearance));
}

PRIVATE inline void squad_item_set_team(s_widget_item *item, short team)
{
	item->flags |= 4;
	item->team_index = team;
}

/* The preview shows the focused squad's players and map with its game type or campaign difficulty.
   The search pauses during the transition, while in a party or while joining one. */
// @retail 0x253339
void c_network_squad_browser_screen::v3()
{
	s_network_squad *squad = (s_network_squad *)network_squad_list_get_focused(&list);
	bool has_game = squad && squad->category;
	c_ui_widget *text;
	c_ui_widget *bitmap;
	long i;

	if (squad)
	{
		/* The separate constructor call matches the original's code. */
#pragma inline_depth(0)
		s_widget_item items[16];
#pragma inline_depth()

		for (i = 0; i < squad->player_count; i++)
		{
			squad_item_set_name(&items[i], squad->player_names[i]);
			if (has_game)
			{
				squad_item_set_appearance(&items[i], squad->player_appearances[i]);
				if (squad->has_teams)
				{
					squad_item_set_team(&items[i], squad->player_teams[i]);
				}
			}
		}
		widget_populate_item_groups(items, this, squad->player_count);
	}
	else
	{
		widget_populate_item_groups(NULL, this, 0);
	}

	text = find_text(2);
	bitmap = find_child(8, 4, false);
	if (text)
	{
		long string_handle;

		if (squad)
		{
			if (has_game)
			{
				switch (squad->category)
				{
				case 1:
					string_handle = 0x1000010d;
					break;
				case 2:
					string_handle = 0x600010f;
					break;
				case 3:
					string_handle = 0x7000110;
					break;
				case 4:
					string_handle = 0x4000237;
					break;
				case 7:
					string_handle = 0xa000113;
					break;
				case 8:
					string_handle = 0xb000115;
					break;
				case 9:
					string_handle = 0x700010e;
					break;
				default:
					string_handle = 0x7000180;
					break;
				}
			}
			else
			{
				string_handle = 0x4000423;
			}
		}
		else
		{
			string_handle = network_squad_list_is_empty(&list) ? 0x8000234 : 0x7000180;
		}
		((c_label_widget_base *)text)->widget_text_set_from_screen(string_handle);
	}
	if (bitmap)
	{
		short index = 10;

		if (squad)
		{
			if (has_game)
			{
				switch (squad->category)
				{
				case 1:
					index = 6;
					break;
				case 2:
					index = 0;
					break;
				case 3:
					index = 3;
					break;
				case 4:
					index = 1;
					break;
				case 7:
					index = 4;
					break;
				case 8:
					index = 8;
					break;
				case 9:
					index = 7;
					break;
				}
				bitmap_widget_set_frame((s_picture_widget_view *)bitmap, index);
			}
			else
			{
				switch (squad->coop_challenge_level)
				{
				case 0:
					index = 0;
					break;
				case 1:
					index = 1;
					break;
				case 3:
					index = 3;
					break;
				case 2:
					index = 2;
					break;
				}
				bitmap_widget_set_frame((s_picture_widget_view *)bitmap, index);
			}
		}
		else
		{
			bitmap_widget_set_frame((s_picture_widget_view *)bitmap, index);
		}
	}

	text = find_text(3);
	bitmap = find_child(8, 1, false);
	if (text)
	{
		if (squad)
		{
			if (has_game)
			{
				s_localized_short_name *entry = (s_localized_short_name *)level_find_multiplayer_map(squad->map_key);

				if (!entry)
				{
					goto no_map_name;
				}
				wchar_t *name = localized_short_name_get(entry);

				text->widget_get_text_buffer()->set_text((word *)name);
			}
			else
			{
				s_localized_name *entry = (s_localized_name *)level_find_campaign_definition(squad->map_key);

				if (!entry)
				{
					goto no_map_name;
				}
				wchar_t *name = localized_name_get(entry);

				text->widget_get_text_buffer()->set_text((word *)name);
			}
		}
		else
		{
		no_map_name:
			((c_label_widget_base *)text)->widget_text_set_from_screen(0x7000180);
		}
	}
	if (bitmap)
	{
		bitmap_widget_set_bitmap((s_picture_widget_view *)bitmap, 0);
		if (squad)
		{
			if (squad->category)
			{
				s_session_entry_c_view *entry = (s_session_entry_c_view *)level_find_multiplayer_map(squad->map_key);

				if (entry)
				{
					bitmap_widget_set_bitmap((s_picture_widget_view *)bitmap, bitmap_tag_get_bitmap(entry->s_bitmap_tag, 0));
				}
			}
			else
			{
				s_session_entry_b_view *entry = (s_session_entry_b_view *)level_find_campaign_definition(squad->map_key);

				if (entry)
				{
					bitmap_widget_set_bitmap((s_picture_widget_view *)bitmap, bitmap_tag_get_bitmap(entry->s_bitmap_tag, 0));
				}
			}
		}
	}
	for (i = 0; i < sizeof(squad->player_names) / sizeof(squad->player_names[0]); i++)
	{
		text = find_child(6, (short)(i + 4), false);
		bitmap = find_child(8, (short)(i + 5), false);
		if (text)
		{
			if (squad)
			{
				if (i < squad->player_count)
				{
					text->is_visible = true;
					text->widget_get_text_buffer()->set_text(squad->player_names[i]);
				}
				else
				{
					text->is_visible = false;
				}
			}
			else
			{
				text->is_visible = false;
			}
		}
		if (bitmap)
		{
			if (squad)
			{
				bitmap->is_visible = i < squad->player_count;
			}
			else
			{
				bitmap->is_visible = false;
			}
		}
	}
	bool searching = true;

	if (ANIMATION_FLAG(animation, 1) || network_session_manager_session_unready() || network_session_manager_is_joining())
	{
		searching = false;
	}
	list.searching = searching;
	c_ui_widget::v3();
}

long screen_definition_get_block_value(s_screen_definition *definition, long block_index, long index);
bool session_hopper_is_team_limited(void);

// The lobby shows the variant's game type icon and up to five settings.
// @retail 0x2501c0
void session_lobby_screen_update_variant_info(c_session_lobby_screen *screen, s_game_variant *variant)
{
    short indices[5];
    long extra;
    long i;
    switch (screen->mode)
    {
    case 0:
        for (i=0; i<5; ++i) indices[i]=(short)(i+6);
        extra=47;
        break;
    case 1:
        memset(indices, 0xff, sizeof(indices));
        extra=42;
        break;
    case 2:
        for (i=0; i<5; ++i) indices[i]=(short)(i+6);
        extra=47;
        break;
    default:
        memset(indices, 0xff, sizeof(indices));
        extra=NONE;
        break;
    }
    c_ui_widget *settings[5];
    for (i=0; i<5; ++i)
        settings[i]=screen->find_text(indices[i]);
    c_ui_widget *title=screen->find_child(6, 3, false);
    c_label_widget_base *caption=(c_label_widget_base *)screen->find_child(6, 4, false);
    c_ui_widget *bitmap=screen->find_child(8, 4, false);
    c_ui_widget *extra_text=screen->find_text((short)extra);
    if (variant)
    {
        s_screen_definition *definition=screen_get_definition(screen);
        if (title) title->is_visible=true;
        if (caption) caption->widget_text_set_from_screen(0xf0001df);
        game_variant_show_type_icon((byte *)variant, bitmap);
        if (definition)
        {
            word separator[0x100];
            separator[0]=0;
            if (definition->string_list_index!=NONE)
                localized_text_copy(definition->string_list_index, screen_definition_get_block_value(definition, 0, 0), separator);
            for (i=0; i<5; ++i)
                game_variant_setting_show_text(variant, i, settings[i], separator, screen->text[i].text);
        }
    }
    if (extra_text) extra_text->is_visible=g_postgame_player_count>0;
}

// The final pane shows the game type, up to six settings and the map.
// It lists team names for type 5 playlists, where each party forms its own team.
// @retail 0x251d84
void matchmaking_screen_update_game_info(c_matchmaking_screen *screen)
{
    struct s_local_text
    {
        word text[0x100];
        word *data() { return text; }
    };
    byte *variant=network_session_interface_get_data_4db0();
    c_ui_widget *title=screen->find_child(6, 2, false);
    c_ui_widget *teams=screen->find_child(6, 13, false);
    c_ui_widget *setting0=screen->find_child(6, 6, false);
    c_ui_widget *setting1=screen->find_child(6, 7, false);
    c_ui_widget *setting2=screen->find_child(6, 8, false);
    c_ui_widget *setting3=screen->find_child(6, 9, false);
    c_ui_widget *setting4=screen->find_child(6, 10, false);
    c_ui_widget *setting5=screen->find_child(6, 11, false);
    c_label_widget_base *caption=(c_label_widget_base *)screen->find_child(6, 4, false);
    c_ui_widget *bitmap=screen->find_child(8, 12, false);
    if (caption) caption->widget_text_set_from_screen(0xf0001df);
    if (session_hopper_is_team_limited())
    {
        s_local_text buffer;
        buffer.text[0]=0;
        matchmaking_append_team_names(screen, buffer.text);
        teams->widget_get_text_buffer()->set_text(buffer.data());
    }
    if (variant && setting5)
    {
        s_screen_definition *definition=screen_get_definition(screen);
        game_variant_show_type_icon(variant, bitmap);
        if (definition)
        {
            s_local_text separator;
            separator.text[0]=0;
            if (definition->string_list_index!=NONE)
                localized_text_copy(definition->string_list_index, screen_definition_get_block_value(definition, 0, 0), separator.text);
            game_variant_setting_show_text((s_game_variant *)variant, 0, setting0, separator.text, screen->texts[0].text);
            game_variant_setting_show_text((s_game_variant *)variant, 1, setting1, separator.text, screen->texts[1].text);
            game_variant_setting_show_text((s_game_variant *)variant, 2, setting2, separator.text, screen->texts[2].text);
            game_variant_setting_show_text((s_game_variant *)variant, 3, setting3, separator.text, screen->texts[3].text);
            game_variant_setting_show_text((s_game_variant *)variant, 4, setting4, separator.text, screen->texts[4].text);
            game_variant_setting_show_text((s_game_variant *)variant, 5, setting5, separator.text, screen->texts[5].text);
        }
    }
    if (title) title->is_visible=network_session_manager_get_value49ac()!=NONE;
    matchmaking_screen_update_map_image(screen);
}

void window_manager_online_menu_close(void);

// A pane change restarts the timer for leaving. The screen closes the online menu as the search
// advances and plays a sound when the game details appear.
// @retail 0x251b39
void c_matchmaking_screen::v3()
{
    if (!ANIMATION_FLAG(animation, 1))
    {
        long state=matchmaking_screen_get_pane();
        if (current_pane!=state)
        {
            long delta=state;
            select_pane((short *)&delta);
            matchmaking_stage=session_matchmaking_get_stage();
            current_pane=state;
            pane_start_time=network_clock_now();
            if (current_pane>=1)
                window_manager_online_menu_close();
            if (state==3)
                ui_play_sound(12);
            function_22ecb4_2(true);
        }
        switch (state)
        {
        case 0: matchmaking_screen_update_title(this); break;
        case 1: matchmaking_screen_update_gathering(this); break;
        case 2: goto poll_members;
        case 3: matchmaking_screen_update_game_info(this); break;
        }
    poll_members:
        if (!online_is_logged_on() || !player_slot_count_active())
        {
            matchmaking_stage=1;
            matchmaking_screen_ask_to_leave(this, 0);
        }
    }
    c_ui_widget::v3();
}
