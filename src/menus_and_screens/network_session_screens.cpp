// @flags /O1 /Gr
/* The squad browser lets players host a game or join a squad (a party of players). In the lobby, players can
   change teams and the leader can start the countdown. The matchmaking screen shows the
   search progress, the players gathered so far and the game they will play. A hopper is the
   matchmaking playlist whose rules set player and team limits. The lobby also opens the last game's results and
   sometimes asks before a player leaves.
   Start at c_network_squad_browser_screen::update_tree and c_matchmaking_screen::update_tree near the end.
   The lobby's own update_tree, which calls the session_lobby_screen functions here, is in session_lobby_screen.cpp.
   Calls such as ((c_widget *)this)->c_widget::initialize() run what all lists have in common (ui_widget_base.h). */

#include "string_handles.h"
#include "saved_game_variant_types.h"
#include "settings_menu_rows.h"
#include "network_session_description.h"
#include "game_loop.h"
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

#include "network_session_screens.h"
#include "session_search_results.h"
#include "session_lobby.h"
#include "session_lobby_screen.h"
#include "network_session_leader_query.h"
#include "session_local_users.h"
#include "window_manager.h"
#include "record_pool.h"
#include "game_variant_settings.h"
#include "game_variant_fields.h"
#include "localized_string_tables.h"
#include "saved_game_localized_names.h"
#include "unicode_string_format.h"
#include "postgame_statistics.h"
#include "network_voice.h"
#include "online_tasks.h"
#include "session_lobby_hosting.h"
#include "player_slot_state.h"
#include "ui_drawing_and_resources.h"
#include "party_and_match_sessions.h"
#include "player_slots.h"
#include "window_manager_events.h"
#include "level_catalog.h"
#include "level_definitions.h"
#include "online_daily_message.h"
#include "name_buffer.h"
#include "list_widget_navigation.h"
#include "widget_item_range.h"
#include "ui_definition_lookups.h"
#include "ui_widgets.h"
#include "unicode_strings.h"
#include "screen_widget_core.h"
#include "squad_settings_screen.h"
#include "bitmap_tag_lookups.h"
#include "widget_buttons_and_text.h"
#include "signin_screen.h"
#include "localized_definition_text.h"

#pragma intrinsic(memset, memcpy, memcmp)

#include "screen_ids.h"
#include "window_manager_variables.h"

// Show Start and Settings to the party leader and the waiting message to everyone else.
// Enable the buttons in the lobby unless a local player is choosing a team or the game
// is counting down, starting or running. Save and restore the leader's focus as the buttons disable and enable.
// @retail 0x250dae
void session_lobby_screen_update_leader_buttons(c_session_lobby_screen *screen)
{
	if (ANIMATION_FLAG(screen->animation, _animation_closing_bit))
		return;
	bool is_leader = network_session_manager_is_leader();
	// Some functions return their yes or no as a long. Here and below, a cast to byte tests its low byte to match
	// the original's code.
	bool enabled = network_session_manager_is_leader() && !(byte)session_lobby_screen_is_any_team_selector_open(screen) &&
		!session_lobby_is_counting_down_starting_or_playing() && network_session_interface_local_is_lobby_leader();
	c_ui_widget *wait_text = 0;
	switch (screen->current_pane)
	{
	case _lobby_pane_custom_game:
	case _lobby_pane_matchmaking:
		wait_text = screen->find_child(_ui_widget_label, _lobby_label_wait_for_leader, false);
		break;
	case _lobby_pane_campaign:
		wait_text = screen->find_child(_ui_widget_label, _lobby_label_wait_for_leader_in_campaign, false);
		break;
	}
	if (is_leader)
	{
		screen->start_button.is_visible = true;
		screen->settings_button.is_visible = true;
		if (wait_text)
			wait_text->is_visible = false;
	}
	else
	{
		screen->start_button.is_visible = false;
		screen->settings_button.is_visible = false;
		if (wait_text)
			wait_text->is_visible = true;
	}
	// Losing leadership moves focus off the buttons without changing the saved choice.
	if (enabled != screen->leader_buttons_enabled)
	{
		if (network_session_manager_is_leader())
		{
			if (enabled)
			{
				if (screen->was_start_button_focused)
					screen->focus_first_child(&screen->start_button);
				else
					screen->focus_first_child(&screen->settings_button);
			}
			else
			{
				screen->was_start_button_focused = screen->start_button.has_focus_in_subtree();
				screen->set_focus(true);
			}
		}
		else
			screen->set_focus(true);
		screen->leader_buttons_enabled = enabled;
	}
}

// Shows one of the rules of the variant's game type: the name of the setting and its value, with the screen's
// separator between them. A missing option leaves the value blank.
// @retail 0x25092c
void game_variant_setting_show_text(s_game_variant *variant, long index, c_ui_widget *widget, word const *separator,
	word *buffer)
{
	word title[k_localized_text_capacity];
	word value[k_localized_text_capacity];
	title[0] = 0;
	value[0] = 0;
	long category;
	switch (variant->engine_type)
	{
	case _match_engine_capture_the_flag:
		category = k_first_variant_lobby_page + _variant_page_type_capture_the_flag;
		break;
	case _match_engine_slayer:
		category = k_first_variant_lobby_page + _variant_page_type_slayer;
		break;
	case _match_engine_oddball:
		category = k_first_variant_lobby_page + _variant_page_type_oddball;
		break;
	case _match_engine_king_of_the_hill:
		category = k_first_variant_lobby_page + _variant_page_type_king_of_the_hill;
		break;
	case _match_engine_juggernaut:
		category = k_first_variant_lobby_page + _variant_page_type_juggernaut;
		break;
	case _match_engine_territories:
		category = k_first_variant_lobby_page + _variant_page_type_territories;
		break;
	case _match_engine_assault:
		category = k_first_variant_lobby_page + _variant_page_type_assault;
		break;
	default:
		category = NONE;
		break;
	}
	// The lobby page maps each row to a variant setting.
	s_game_variant_setting_category *settings = game_variant_settings_find_category(category);
	if (settings && index >= 0 && index < settings->setting_count)
	{
		s_tag_reference_8 const *reference = &settings->settings[index];
		if (reference->tag_index != NONE)
		{
			s_game_variant_setting_definition *definition =
				(s_game_variant_setting_definition *)g_tag_instances[reference->tag_index & k_tag_index_mask].bytes;
			s_game_variant_setting_option *option = game_variant_setting_find_option(definition,
				game_variant_read_menu_option(variant, definition->setting_index));
			localized_text_copy(definition->string_list_index, definition->name_string, title);
			if (option)
				localized_text_copy(definition->string_list_index, option->name_string, value);
		}
	}
	// A rule without a title leaves the label untouched.
	if (widget && (long)unicode_string_length_bounded(title) > 0)
	{
		unicode_string_format(buffer, (word const *)L"%s%s%s", title, separator, value);
		widget->widget_get_text()->set_text(buffer);
		widget->is_visible = true;
	}
}

/* Shows who may join the lobby. Offline games hide the label. */
// @retail 0x250155
void c_session_lobby_screen::update_privacy_text()
{
	long index;

	switch (current_pane)
	{
	case _lobby_pane_custom_game:
		index = _lobby_label_privacy;
		break;
	case _lobby_pane_campaign:
		index = _lobby_label_privacy_in_campaign;
		break;
	case _lobby_pane_matchmaking:
		index = _lobby_label_privacy;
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
			case _lobby_privacy_open:
				text->widget_text_set_from_screen(_text_lobby_open);
				break;
			case _lobby_privacy_invite_only:
				text->widget_text_set_from_screen(_text_lobby_invite_only);
				break;
			case _lobby_privacy_closed:
				text->widget_text_set_from_screen(_text_lobby_closed);
				break;
			}
		}
	}
}

// Creates the player list for the controllers sharing the matchmaking screen.
// @retail 0x251469
c_matchmaking_list::c_matchmaking_list(word user_flags) :
	c_ui_item_list(user_flags)
{
}

// Creates the matchmaking list's pool of rows. It has room for all player slots, with or without a player.
// @retail 0x2514d7
void c_matchmaking_list::initialize()
{
	data = user_interface_data_new("matchmaking list", MAXIMUM_PLAYERS_PER_SESSION, sizeof(s_list_item_record));
	if (data)
	{
		record_pool_activate(data);
	}
	((c_widget *)this)->c_widget::initialize();
}

// @retail 0x251497 deleting c_matchmaking_list
// @retail 0x2514b5 destructor c_matchmaking_list

long network_clock_now(void);

/* Set when a player here confirms leaving matchmaking. The lobby then leaves out the cancellation notice. */
bool g_matchmaking_leave_confirmed;

/* The panes show the search, players gathered so far, wait for the match and game to be played.
   A playlist with party limits restricts the size of a party. It shows only the party while
   players gather and wait. */
enum e_matchmaking_pane
{
	_matchmaking_pane_search = 0,
	_matchmaking_pane_gathering,
	_matchmaking_pane_waiting,
	_matchmaking_pane_game
};

/* The screen that the party sees from the search for a match to its start. */
class c_matchmaking_screen : public c_ui_screen
{
public:
	c_matchmaking_screen(long channel, long window_slot, word user_flags);

	virtual bool on_event(s_widget_event *event);
	virtual void update_tree();
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	long get_title();

	long matchmaking_stage;       /* the e_matchmaking_stage that chooses the title */
	long pane_start_time;         /* network clock in milliseconds */
	long current_pane;            /* an e_matchmaking_pane */
	long message_refresh_time;    /* network clock in milliseconds when the wait for the next announcement began */
	bool has_checked_message;     /* the screen has tried to read an announcement since then */
	s_lobby_text_buffer texts[k_lobby_text_buffer_count]; /* one line for each setting of the game */
	s_ui_string_buffer announcement;
	c_matchmaking_list list;
};

/* Open the last game's results screen for this controller if the statistics include at least one player. */
// @retail 0x2510aa
void postgame_lobby_show_last_game_results(long controller_index)
{
	if (g_postgame_player_count > 0)
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters, 0, 0, 1 << controller_index,
			_window_channel_submenu,
			k_window_channel_shared_window, (long)postgame_last_game_statistics_screen_load);
		parameters.load(&parameters);
	}
}

// Returns the loader that reopens the matchmaking screen.
// @retail 0x25137e
screen_load_proc c_matchmaking_screen::get_load_proc()
{
	return matchmaking_screen_load;
}

/* The image of a player's row that shows the voice icon (e_voice_icon_frame). */
enum { _player_row_voice_image = 0 };

// Hides the voice icon on a row without a player.
// @retail 0x251963
void player_list_item_hide_voice_icon(c_ui_widget *item)
{
	c_ui_widget *bitmap = item->find_child(_ui_widget_image, _player_row_voice_image, false);

	if (bitmap)
	{
		bitmap->is_visible = false;
	}
}

/* Shows whether the player is speaking, silent or unable to talk.
   NONE leaves the icon unchanged. */
// @retail 0x251977
void player_list_item_show_voice_icon(c_ui_widget *item, long player)
{
	c_ui_widget *bitmap = item->find_child(_ui_widget_image, _player_row_voice_image, false);

	if (bitmap && player != NONE)
	{
		short frame;

		if (voice_player_can_talk(player))
		{
			// False gives _voice_icon_speaking, true _voice_icon_silent.
			frame = !voice_player_is_speaking(player);
		}
		else
		{
			frame = _voice_icon_cannot_speak;
		}
		bitmap_widget_set_frame((c_ui_image *)bitmap, frame);
		bitmap->is_visible = true;
	}
}

// Queues a matchmaking screen and returns it. Supply a valid channel and window slot.
// Some channels use the slot without checking it. If the queue rejects the screen,
// it frees it and the returned pointer is invalid.
// @retail 0x2519bb
c_ui_screen *__stdcall matchmaking_screen_load(s_screen_parameters *parameters)
{
	c_matchmaking_screen *screen = new c_matchmaking_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Starts on the search pane with no announcement or confirmed departure.
// @retail 0x2519f7
c_matchmaking_screen::c_matchmaking_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_matchmaking, channel, window_slot, user_flags),
	matchmaking_stage(_matchmaking_stage_none),
	current_pane(_matchmaking_pane_search),
	message_refresh_time(network_clock_now()),
	has_checked_message(false),
	list(user_flags)
{
	g_matchmaking_leave_confirmed = false;
}

// @retail 0x251a73 deleting c_matchmaking_screen
// @retail 0x251a91 destructor c_matchmaking_screen

// Returns true to close the dialog for any controller.
// @retail 0x2523b7
bool __stdcall dialog_callback_accept(long controller)
{
	return true;
}

enum
{
	k_browser_row_count = 5,
	k_maximum_search_results = 32
};

/* The browser shows five rows at a time, with room for all results and a row for creating a squad. */
class c_squad_browser_list : public c_ui_item_list
{
public:
	c_squad_browser_list(word user_flags, bool is_online);

	virtual void dispose();
	virtual void update_tree();
	virtual bool on_event(s_widget_event *event) { return c_ui_item_list::on_event(event); }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);
	virtual void *get_item_data() { return items; }

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_browser_row_count];
	long unused_308;                      /* nothing reads it */
	c_list_item_handler handler;
	bool searching;
	bool is_online;
};

/* The screen around that list. It shows the players, game and map of the focused squad. */
class c_network_squad_browser_screen : public c_screen_with_menu
{
public:
	c_network_squad_browser_screen(long channel, long window_slot, word user_flags, bool is_online);

	virtual void dispose();
	virtual bool on_event(s_widget_event *event);
	virtual void update_tree();
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_squad_browser_list list;
	bool is_online;
	bool has_requested_search;
	bool unused_93e;
};

void __stdcall network_squad_browser_rebuild_items(c_squad_browser_list *list);

/* One entry of the squad browser's list. Only rows for existing squads have an index into the current search. */
struct s_network_squad_datum
{
	short salt;
	short padding_before_index;
	long index;
	bool create;                          /* the row for creating a squad */
	byte padding_after_create[3];
};

long g_network_squad_browser_focused_index = NONE;     /* nothing reads it */

// Creates the browser rows and registers the handler for hosting or joining a squad.
// @retail 0x252b72
c_squad_browser_list::c_squad_browser_list(word user_flags, bool is_online) :
	c_ui_item_list(user_flags),
	unused_308(0),
	handler(this, (list_item_method)&c_squad_browser_list::handle_item)
{
	g_network_squad_browser_focused_index = NONE;
	searching = false;
	this->is_online = is_online;
	data = user_interface_data_new("network squad list", k_maximum_search_results + 1, sizeof(s_network_squad_datum));
	record_pool_activate(data);
	network_squad_browser_rebuild_items(this);
	delegate_register(&item_handlers, &handler);
}

// Act on the selected squad browser row. The first row tries to host a new game.
// Other rows try to join a listed squad with fewer than 16 players.
// @retail 0x2530ec
void c_squad_browser_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (data && *item != NONE)
	{
		s_network_squad_datum *datum = &((s_network_squad_datum *)data->data)[*item & k_record_pool_index_mask];

		if (datum->create)
		{
			if (session_lobby_host_new_game(false, is_online))
			{
				session_lobby_initialize_game(_lobby_game_custom);
			}
		}
		else
		{
			long index = datum->index;
			s_session_description *squad;

			if (index != NONE && session_search_menu_has_result(index) &&
				(squad = (s_session_description *)session_search_menu_get_description(index)) != 0)
			{
				if (squad->player_count >= k_session_description_maximum_players)
				{
					dialog_ok_show(_window_channel_dialog, _dialog_join_game_full, k_window_channel_shared_window,
						player_slots_signed_in_mask(), 0, 0);
				}
				else
				{
					session_search_menu_join(index);
					return;
				}
			}
			ui_play_sound(_ui_sound_error);
		}
	}
}

// Refreshes rows during the search and saves the focused result's index, or NONE
// for the creation row. No focus leaves the saved index unchanged.
// @retail 0x252ea0
void c_squad_browser_list::update_tree()
{
	long datum_index;

	network_squad_browser_rebuild_items(this);
	datum_index = get_focused_datum();
	if (datum_index != NONE && data)
	{
		g_network_squad_browser_focused_index =
			((s_network_squad_datum *)data->data)[datum_index & k_record_pool_index_mask].index;
	}
	((c_widget *)this)->c_widget::update_tree();
}

struct s_network_address_and_port;
bool transport_get_title_address(XNADDR *xnaddr, s_network_address_and_port *address);

/* Start or stop the search and rebuild the squad list from replies while searching.
   Omit this machine's reply when both addresses are available and match. If the row count changes or a record
   disappears, reassign the visible rows and try to restore focus by position. */
// @retail 0x252ed8
void __stdcall network_squad_browser_rebuild_items(c_squad_browser_list *list)
{
	// Taking the list address keeps the argument on the stack as in the original.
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

			/* Put the creation row first, then results with the reply flag. */
			old_count = list->data->actual_count;
			record_pool_release_all(list->data);
			datum_index = record_pool_allocate(list->data);
			datum = &((s_network_squad_datum *)list->data->data)[datum_index & k_record_pool_index_mask];
			datum->index = NONE;
			datum->create = true;
			for (index = session_search_menu_next(NONE); index != NONE; index = session_search_menu_next(index))
			{
				bool own = false;
				s_session_description *squad;
				s_session_search_result *entry;

				if (session_search_menu_has_result(index))
				{
					squad = (s_session_description *)session_search_menu_get_description(index);
					entry = session_search_results_get(index);
				}
				else
				{
					squad = NULL;
					entry = NULL;
				}
				if (have_address && squad)
				{
					own = memcmp(&squad->host_address, &address, sizeof(address)) == 0;
				}
				if (entry && entry->reply_received && !own)
				{
					datum_index = record_pool_allocate(list->data);
					if (datum_index == NONE)
					{
						break;
					}
					datum =
						&((s_network_squad_datum *)list->data->data)[datum_index & k_record_pool_index_mask];
					datum->create = false;
					datum->index = index;
				}
			}

			/* Reuse rows with valid records, even though the rebuilt list can assign an old index to a new squad. */
			changed = list->items[0].datum_index == NONE || old_count != list->data->actual_count;
			for (i = 0; i < k_browser_row_count; i++)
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
				for (i = 0; i < k_browser_row_count; i++)
				{
					list->items[i].datum_index = NONE;
				}
				datum_index = record_pool_next_used(list->data, NONE);
				for (i = 0; i < k_browser_row_count && datum_index != NONE; i++)
				{
					list->items[i].datum_index = datum_index;
					datum_index = record_pool_next_used(list->data, datum_index);
				}
				list->select_datum(focused);
			}
		}
	}
}

/* Browser labels pair each displayed state with public, invite-only or closed.
   Joining has no label. */
enum
{
	_text_browser_create_squad = 0xf000236,
	_text_browser_nothing_found = 0x8000234,
	_text_browser_unknown = 0x7000180,
	_text_variant_name = 0xf0001df,

	_text_squad_none_public = 0x9000238,
	_text_squad_none_private = 0xb00023f,
	_text_squad_none_closed = 0xb000246,
	_text_squad_lobby_public = 0x9000239,
	_text_squad_lobby_private = 0xb000240,
	_text_squad_lobby_closed = 0xb000247,
	_text_squad_matchmaking_public = 0x1000023a,
	_text_squad_matchmaking_private = 0x12000241,
	_text_squad_matchmaking_closed = 0x12000248,
	_text_squad_start_public = 0x1200023c,
	_text_squad_start_private = 0x14000243,
	_text_squad_start_closed = 0x1400024a,
	_text_squad_in_game_public = 0xb00023d,
	_text_squad_in_game_private = 0xd000244,
	_text_squad_in_game_closed = 0xd00024b,
	_text_squad_post_game_public = 0xd00023e,
	_text_squad_post_game_private = 0xf000245,
	_text_squad_post_game_closed = 0xf00024c
};

/* The labels of a row in the browser. */
enum
{
	_browser_row_name_label = 0,
	_browser_row_state_label
};

// Shows the squad's name, state and privacy. The first row offers to create a squad.
// A missing description leaves both labels blank.
// @retail 0x252c6a
void c_squad_browser_list::bind_item_row(c_ui_widget *item, long unused)
{
	c_ui_widget *name_text = item->find_child(_ui_widget_label, _browser_row_name_label, false);
	c_ui_widget *state_text = item->find_child(_ui_widget_label, _browser_row_state_label, false);
	long datum_index = widget_as_list_row(item)->datum_index;

	if (datum_index != NONE)
	{
		s_network_squad_datum *datum =
			&((s_network_squad_datum *)data->data)[datum_index & k_record_pool_index_mask];

		// the name of the squad
		if (name_text)
		{
			if (datum->create)
			{
				((c_label_widget_base *)name_text)->widget_text_set_from_screen(_text_browser_create_squad);
			}
			else
			{
				long index = datum->index;
				word *name = L"";
				s_session_description *squad;

				if (index != NONE && session_search_menu_has_result(index) &&
					(squad = (s_session_description *)session_search_menu_get_description(index)) != 0)
				{
					name = squad->name;
				}
				name_text->widget_get_text()->set_text(name);
			}
		}
		// what the squad does, and who can join it
		if (state_text)
		{
			state_text->widget_get_text()->set_text(L"");
			if (!datum->create)
			{
				long index = datum->index;
				s_session_description *squad;

				if (index != NONE && session_search_menu_has_result(index) &&
					(squad = (s_session_description *)session_search_menu_get_description(index)) != 0)
				{
					long string_handle = _string_id_none;
					bool is_public = squad->privacy == _network_session_privacy_public;
					bool is_private = squad->privacy == _network_session_privacy_private;
					bool is_closed = squad->privacy == _network_session_privacy_closed;

					switch (squad->state)
					{
					case _session_manager_state_none:
						if (is_public)
						{
							string_handle = _text_squad_none_public;
						}
						else if (is_private)
						{
							string_handle = _text_squad_none_private;
						}
						else if (is_closed)
						{
							string_handle = _text_squad_none_closed;
						}
						break;
					case _session_manager_state_pre_game:
						if (is_public)
						{
							string_handle = _text_squad_lobby_public;
						}
						else if (is_private)
						{
							string_handle = _text_squad_lobby_private;
						}
						else if (is_closed)
						{
							string_handle = _text_squad_lobby_closed;
						}
						break;
					case _session_manager_state_matchmaking:
						if (is_public)
						{
							string_handle = _text_squad_matchmaking_public;
						}
						else if (is_private)
						{
							string_handle = _text_squad_matchmaking_private;
						}
						else if (is_closed)
						{
							string_handle = _text_squad_matchmaking_closed;
						}
						break;
					case _session_manager_state_start_game:
					case _session_manager_state_start_match:
						if (is_public)
						{
							string_handle = _text_squad_start_public;
						}
						else if (is_private)
						{
							string_handle = _text_squad_start_private;
						}
						else if (is_closed)
						{
							string_handle = _text_squad_start_closed;
						}
						break;
					case _session_manager_state_in_game:
					case _session_manager_state_in_match:
						if (is_public)
						{
							string_handle = _text_squad_in_game_public;
						}
						else if (is_private)
						{
							string_handle = _text_squad_in_game_private;
						}
						else if (is_closed)
						{
							string_handle = _text_squad_in_game_closed;
						}
						break;
					case _session_manager_state_post_game:
					case _session_manager_state_post_match:
						if (is_public)
						{
							string_handle = _text_squad_post_game_public;
						}
						else if (is_private)
						{
							string_handle = _text_squad_post_game_private;
						}
						else if (is_closed)
						{
							string_handle = _text_squad_post_game_closed;
						}
						break;
					}
					((c_label_widget_base *)state_text)->widget_text_set_from_screen(string_handle);
				}
			}
		}
	}
}

// @retail 0x252c0a deleting c_squad_browser_list
// @retail 0x252c28 destructor c_squad_browser_list

// Clear the saved search result index and dispose of the browser list.
// @retail 0x252c5e
void c_squad_browser_list::dispose()
{
	g_network_squad_browser_focused_index = NONE;
	((c_widget *)this)->c_widget::dispose();
}

c_ui_screen *__stdcall network_squad_browser_screen_load_online(s_screen_parameters *parameters);

// Queues a System Link squad browser and returns it. Supply a valid channel and window slot.
// Some channels use the slot without checking it. If the queue rejects the screen,
// it frees it and the returned pointer is invalid.
// @retail 0x253185
c_ui_screen *__stdcall network_squad_browser_screen_load_system_link(s_screen_parameters *parameters)
{
	c_network_squad_browser_screen *screen = new c_network_squad_browser_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags, false);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Queues an online squad browser and returns it. Supply a valid channel and window slot.
// Some channels use the slot without checking it. If the queue rejects the screen,
// it frees it and the returned pointer is invalid.
// @retail 0x2531c9
c_ui_screen *__stdcall network_squad_browser_screen_load_online(s_screen_parameters *parameters)
{
	c_network_squad_browser_screen *screen = new c_network_squad_browser_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags, true);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Build the squad browser and its list for Xbox Live or System Link. Both searches use the same layout.
// @retail 0x253221
c_network_squad_browser_screen::c_network_squad_browser_screen(long channel, long window_slot, word user_flags,
	bool is_online) :
	c_screen_with_menu(_screen_find_party, channel, window_slot, user_flags, &list),
	list(user_flags, is_online)
{
	this->is_online = is_online;
	has_requested_search = false;
	unused_93e = false;
}

// @retail 0x253268 deleting c_network_squad_browser_screen
// @retail 0x253286 destructor c_network_squad_browser_screen

// Returns the loader that reopens the browser on the same network.
// @retail 0x25320d
screen_load_proc c_network_squad_browser_screen::get_load_proc()
{
	return is_online ? network_squad_browser_screen_load_online : network_squad_browser_screen_load_system_link;
}

// Build and initialize the matchmaking screen with the player list in its first pane.
// @retail 0x251aa6
void c_matchmaking_screen::load(void *parameters)
{
	// The original looks up the screen tag even though the layout does not use the result.
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	// No container and one pane, which has no buttons, only the list.
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, &list, 0 }
		}
	};

	build(&layout);
	c_ui_widget::initialize();
}

/* Try to clear the local leader's editing flag when the shared submenu has no screen open or pending. */
// @retail 0x2507dc
void session_lobby_clear_leader_in_settings(void)
{
	if (network_session_manager_is_leader() && session_leader_is_in_settings() &&
		!channel_window_has_screen(&g_window_manager.submenu_windows[k_window_channel_shared_window]))
	{
		session_leader_set_editing(false);
	}
}

/* Return true if the live session has a map ID, a nonempty scenario path, variant data
   and either a campaign ID or a game type from 1 through 9, including unused slots 5 and 6. */
// @retail 0x2510e1
bool session_lobby_has_valid_game(void)
{
	bool result = false;
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();
	long campaign_id;
	long map_id;

	if (session_lobby_get_map(&campaign_id, &map_id) && variant)
	{
		if (campaign_id != NONE)
		{
			result = true;
		}
		else
		{
			long engine_type = variant->engine_type;

			if (engine_type >= _match_engine_capture_the_flag && engine_type <= _match_engine_assault)
			{
				result = true;
			}
		}
	}
	return result;
}

// Try to restore the custom game from the last saved map ID and variant. Campaign play can also save that ID.
// Fall back to the multiplayer map with the lowest ID and default Slayer rules.
// Always return true so the lobby clears its invalid settings flag.
// @retail 0x251121
bool session_lobby_repair_custom_game(void)
{
	switch (session_lobby_get_mode())
	{
	case _lobby_mode_local_custom_game:
	case _lobby_mode_system_link_custom_game:
	case _lobby_mode_online_custom_game:
		session_lobby_restore_custom_game();
		break;
	}
	return true;
}

/* Returns how many teams the map allows in the variant's game type. The team selector always has at least one choice,
   even if the map or game type is missing. */
// @retail 0x251139
long session_lobby_get_maximum_teams(void)
{
	if (session_lobby_has_valid_game())
	{
		s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();
		long map_id;
		long campaign_id;
		s_multiplayer_level_entry *map;

		session_lobby_get_map(&campaign_id, &map_id);
		map = level_find_multiplayer_map(map_id);
		if (map)
		{
			long engine_type = variant->engine_type;

			if (engine_type >= _match_engine_capture_the_flag && engine_type <= _match_engine_assault)
			{
				long count = map->maximum_teams[engine_type];

				if (count > 1)
				{
					return count;
				}
			}
		}
	}
	return 1;
}

// Return true if the lobby should pulse this status message.
// Only some warnings about what prevents the game from starting pulse.
// @retail 0x251188
bool session_lobby_status_is_pulsing(long status)
{
	bool result = false;

	switch (status)
	{
	case _lobby_status_unused_2:
	case _lobby_status_map_failed_elsewhere:
	case _lobby_status_map_failed_here:
	case _lobby_status_wrong_players_or_teams:
	case _lobby_status_playlist_without_party:
	case _lobby_status_playlist_unknown:
	case _lobby_status_unused_13:
	case _lobby_status_unused_15:
	case _lobby_status_playlist_too_few_players:
	case _lobby_status_playlist_too_many_players:
	case _lobby_status_playlist_player_without_clan:
	case _lobby_status_playlist_different_clans:
	case _lobby_status_playlist_too_little_bandwidth:
	case _lobby_status_playlist_maps_missing:
	case _lobby_status_playlist_has_guests:
	case _lobby_status_playlist_access_level_too_low:
		result = true;
		break;
	}
	return result;
}

/* Warn the player on this controller that they cannot sign out while their guests are still signed in. */
// @retail 0x2512d3
void session_lobby_warn_guests_signed_in(long controller)
{
	dialog_ok_show(_window_channel_submenu, _dialog_guests_still_signed_in, k_window_channel_shared_window,
		(word)(1 << controller), 0, 0);
}

// Request a countdown interruption for this controller's session user.
// The leader asks to stop. Other players can request ten seconds while the countdown is visible.
// @retail 0x25122f
void session_lobby_stop_or_restart_countdown(long controller)
{
	// The original counts the machines here and drops the result.
	session_party_machine_count();
	session_lobby_interrupt_countdown(controller, k_countdown_restart_seconds);
}

// Try to interrupt the countdown after sign-out. This callback can run immediately or later.
// The session user is already gone, so no request goes out.
// @retail 0x2512ec
void __stdcall session_lobby_sign_out_done(long controller, bool completed_immediately)
{
	session_lobby_stop_or_restart_countdown(controller);
}

// Start leaving the party and return true to close the dialog.
// First request a countdown interruption. Leave even if the request fails.
// @retail 0x25132e
bool __stdcall session_lobby_leave_confirmed(long controller)
{
	session_lobby_stop_or_restart_countdown(controller);
	session_lobby_begin_leave(controller);
	return true;
}

// Start leaving as leader and return true to close the dialog.
// Try to pass leadership to the first remote player. Leave even if the transfer fails.
// @retail 0x251345
bool __stdcall session_lobby_leader_leave_confirmed(long controller)
{
	session_lobby_stop_or_restart_countdown(controller);
	session_party_transfer_leadership(NONE);
	session_lobby_begin_leave(controller);
	return true;
}

// Try to sign out this profile. For the last local non-guest, the whole machine leaves instead.
// If online removal yields no task, the profile stays cleared and the callback never runs.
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

// Ask the only signed-in player to confirm leaving, or one of several to confirm sign-out.
// Guests and offline players count.
// @retail 0x251284
void session_lobby_ask_to_leave(long controller)
{
	if (player_slot_count_active() == 1)
	{
		dialog_choice_show(_window_channel_submenu, _dialog_leave_lobby, k_window_channel_shared_window,
			(1 << controller),
			session_lobby_leave_confirmed, 0, 0);
	}
	else
	{
		player_slot_profile_get(controller)->confirm_sign_out(session_lobby_sign_out_done, _dialog_leave_lobby);
	}
}

// With one other machine, ask the leader to confirm leaving.
// With more, offer to transfer leadership while staying in the party.
// @retail 0x2512f8
void session_lobby_leader_ask_to_leave(long controller, bool has_one_other_machine)
{
	if (has_one_other_machine)
	{
		dialog_choice_show(_window_channel_submenu, _dialog_leave_lobby, k_window_channel_shared_window,
			(1 << controller),
			session_lobby_leader_leave_confirmed, 0, 0);
	}
	else
	{
		window_manager_open_submenu_screen((word)(1 << controller), (long)squad_leader_screen_load);
	}
}

// Handle B or Back for sign-out or departure. Guests skip confirmation.
// The last local non-guest may have to confirm leaving or transfer leadership.
// Other local non-guests must sign out their guests first.
// @retail 0x2511b6
void session_lobby_back_pressed(long controller)
{
	long signed_in_non_guest_count = player_slot_count_signed_in_non_guests();
	long machine_count = session_party_machine_count();

	if (player_slot_is_guest(controller))
	{
		session_lobby_remove_controller(controller);
	}
	else if (signed_in_non_guest_count == 1)
	{
		// The count is one here, so this asks whether another machine is in the party.
		if (machine_count > signed_in_non_guest_count)
		{
			if (network_session_manager_is_leader())
			{
				session_lobby_leader_ask_to_leave(controller, machine_count == 2);
			}
			else
			{
				session_lobby_stop_or_restart_countdown(controller);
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

#include "game_variant_validation.h"

// Return 1 for a custom game whose variant enables teams, 0 otherwise.
// @retail 0x251364
long session_lobby_is_team_game(s_game_variant *variant)
{
	if (variant && (variant->rule_flags & k_variant_teams_flag) && session_lobby_is_custom_game())
	{
		return 1;
	}
	return 0;
}

long network_clock_elapsed(long time);

enum
{
	_text_matchmaking_needs_players = 0xe000761,
	_text_matchmaking_has_enough_players = 0x11000762,
	_text_matchmaking_unnamed_player = 0xe00075e,
	_text_matchmaking_team_separator = 0x6000442,

	k_announcement_refresh_milliseconds = 15000,
	k_leave_block_milliseconds = 60000
};

/* Matchmaking labels and images. Label 7 doubles as the announcement and second game setting. */
enum
{
	_matchmaking_label_title = 2,
	_matchmaking_label_variant = 4,
	_matchmaking_label_status = 5,
	_matchmaking_label_announcement = 7,
	k_first_matchmaking_setting_label = 6,
	_matchmaking_label_team_names = 13,

	_matchmaking_image_map = 10,
	_matchmaking_image_game_type = 12
};

// Update the gathering pane's title, announcement and number of players still needed.
// Hide unavailable counts and keep the last announcement if a read fails.
// @retail 0x251f8d
void matchmaking_screen_update_gathering(c_matchmaking_screen *screen)
{
	long minimum_players = 0;
	long player_count = 0;
	bool has_counts;
	{
		long maximum_players;
		// The function takes the addresses of the counts as longs.
		has_counts = session_matchmaking_get_counts((long)&player_count,
			(long)&maximum_players, (long)&minimum_players);
	}
	c_label_widget_base *title = (c_label_widget_base *)screen->find_child(_ui_widget_label, _matchmaking_label_title,
		false);
	c_label_widget_base *status = (c_label_widget_base *)screen->find_child(_ui_widget_label, _matchmaking_label_status,
		false);
	c_label_widget_base *message = (c_label_widget_base *)screen->find_child(_ui_widget_label,
		_matchmaking_label_announcement, false);
	if (title)
		title->widget_text_set_from_screen(screen->get_title());
	// Try a random announcement on the first update and after each 15-second timer expires.
	if (network_clock_elapsed(screen->message_refresh_time) > k_announcement_refresh_milliseconds)
	{
		screen->has_checked_message = false;
		screen->message_refresh_time = network_clock_now();
	}
	if (!screen->has_checked_message)
	{
		word buffer[k_ui_text_capacity];
		buffer[0] = 0;
		if (message_of_the_day_read(_daily_message_random_line, (s_name_buffer *)buffer))
			name_buffer_set((s_name_buffer *)screen->announcement.text, (wchar_t const *)buffer);
		screen->has_checked_message = true;
	}
	if (message && (long)unicode_string_length_bounded(screen->announcement.text) > 0)
		message->widget_get_text()->set_text(screen->announcement.text);
	// Without a count the screen hides the status.
	if (status)
	{
		if (has_counts)
		{
			long limit = minimum_players;
			if (player_count >= limit)
			{
				status->widget_text_set_from_screen(_text_matchmaking_has_enough_players);
				status->is_visible = true;
			}
			else
			{
				s_string_buffer format;
				word buffer[k_ui_text_capacity];
				buffer[0] = 0;
				format.text[0] = 0;
				format.load((c_widget *)screen, _text_matchmaking_needs_players);
				unicode_string_format(buffer, format.text, limit - player_count);
				status->widget_get_text()->set_text(buffer);
				status->is_visible = true;
			}
		}
		else
			status->is_visible = false;
	}
}

// Return the pane for the current stage of matchmaking. While the match starts, show the waiting pane
// until a countdown is available, then show the game.
// @retail 0x25142f
long matchmaking_screen_get_pane(void)
{
	long result = _matchmaking_pane_search;

	switch (session_matchmaking_get_stage())
	{
	case _matchmaking_stage_gathering:
		result = _matchmaking_pane_gathering;
		break;
	case _matchmaking_stage_match_ready:
		result = _matchmaking_pane_waiting;
		break;
	case _matchmaking_stage_starting:
		result = (network_session_manager_get_countdown_seconds() != NONE) + (long)_matchmaking_pane_waiting;
		break;
	case _matchmaking_stage_match_found:
		result = _matchmaking_pane_game;
		break;
	}
	return result;
}

/* The lobby uses this view of the s_player_properties assigned by the host to fill a player row.
   It reads the clan name as wide characters. It reads the displayed and access levels
   as signed values so that 0xff means NONE. */
struct s_matchmaking_player
{
	word name[k_session_player_name_length];
	dword appearance[sizeof(s_player_appearance) / sizeof(dword)];
	word clan_name[k_clan_name_length];
	long clan_id[sizeof(XUID) / sizeof(long)];
	char team;
	byte handicap;
	char displayed_level;
	byte highest_level;
	byte has_reached_betrayal_limit;
	char access_level;
};
CHECK_OFFSET(s_matchmaking_player, clan_name, offsetof(s_player_properties, clan_name));
CHECK_OFFSET(s_matchmaking_player, clan_id, offsetof(s_player_properties, clan_id));
CHECK_OFFSET(s_matchmaking_player, handicap, offsetof(s_player_properties, handicap));
CHECK_OFFSET(s_matchmaking_player, highest_level, offsetof(s_player_properties, highest_level));
CHECK_OFFSET(s_matchmaking_player, has_reached_betrayal_limit, offsetof(s_player_properties, has_reached_betrayal_limit));
CHECK_OFFSET(s_matchmaking_player, displayed_level, offsetof(s_player_properties, displayed_level));
CHECK_OFFSET(s_matchmaking_player, access_level, offsetof(s_player_properties, access_level));

/* A row shows a player, by the index in the session, an unnamed player or an empty slot (NONE).
   The match counts an unnamed player, but the list does not say who it is.
   This happens when a playlist with party limits lists only the party. */
enum { _matchmaking_row_unnamed_player = MAXIMUM_PLAYERS_PER_SESSION };

/* The parts of a row. The images have these numbers within the row's group. The screen definition supplies the
   artwork, so the code tells no more of image 3 than that a row with a player hides it. */
enum
{
	_matchmaking_row_unnamed_player_label = 0,  /* a listed player's name stands in the group instead */
	_matchmaking_row_group = 0,

	_matchmaking_row_slot_image = 1,
	_matchmaking_row_player_image = 2,
	_matchmaking_row_image_hidden_for_player = 3
};

/* The frames of the slot image. A listed player has the player image instead. */
enum
{
	_matchmaking_slot_frame_empty = 0,
	_matchmaking_slot_frame_unnamed_player
};

/* Appends the names of the match's teams to the text in the buffer. The first player on each team supplies its
   name. The screen supplies the separator between names. */
// @retail 0x251c91
void matchmaking_append_team_names(c_ui_screen *screen, word *buffer)
{
	word separator[k_ui_text_capacity];
	bool team_listed[MAXIMUM_PLAYERS_PER_SESSION] = { false };
	bool first = true;

	separator[0] = 0;
	localized_text_copy(screen_get_definition(screen)->string_list_index, _text_matchmaking_team_separator, separator);
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if (session_match_has_player(i))
		{
			s_matchmaking_player *player = (s_matchmaking_player *)session_match_get_player_properties(i);

			if (!team_listed[player->team])
			{
				if (first)
				{
					unicode_string_append(buffer, player->clan_name, k_ui_text_capacity);
					first = false;
				}
				else
				{
					unicode_string_append(buffer, (word const *)L" ", k_ui_text_capacity);
					buffer[k_ui_text_capacity - 1] = 0;
					unicode_string_append(buffer, separator, k_ui_text_capacity);
					buffer[k_ui_text_capacity - 1] = 0;
					unicode_string_append(buffer, (word const *)L" ", k_ui_text_capacity);
					buffer[k_ui_text_capacity - 1] = 0;
					unicode_string_append(buffer, player->clan_name, k_ui_text_capacity);
				}
				buffer[k_ui_text_capacity - 1] = 0;
				team_listed[player->team] = true;
			}
		}
	}
}

/* Compare two match player indices by team, then by displayed level within the team.
   Return a negative value if the first player comes earlier, zero for a tie or a positive value
   if the second comes earlier. Lower team numbers and higher levels come first. */
// @retail 0x251384
int __cdecl matchmaking_compare_team_and_level(void const *first, void const *second)
{
	s_matchmaking_player *first_player =
		(s_matchmaking_player *)session_match_get_player_properties(*(long const *)first);
	s_matchmaking_player *second_player =
		(s_matchmaking_player *)session_match_get_player_properties(*(long const *)second);

	if (first_player->team > second_player->team)
	{
		return 1;
	}
	if (first_player->team < second_player->team)
	{
		return -1;
	}
	if (first_player->displayed_level < second_player->displayed_level)
	{
		return 1;
	}
	return first_player->displayed_level > second_player->displayed_level ? -1 : 0;
}

// Return -1 if the first player's team number is lower, 1 if higher and 0 if equal.
// Two NONE values compare equal.
// @retail 0x2513c9
int __cdecl matchmaking_compare_team(void const *first, void const *second)
{
	s_matchmaking_player *first_player =
		(s_matchmaking_player *)session_match_get_player_properties(*(long const *)first);
	s_matchmaking_player *second_player =
		(s_matchmaking_player *)session_match_get_player_properties(*(long const *)second);

	if (first_player->team > second_player->team)
	{
		return 1;
	}
	return first_player->team < second_player->team ? -1 : 0;
}

/* Compare two match player indices by displayed level, highest first.
   Return a negative value if the first player has a higher level, zero for equal levels
   or a positive value if the second player has a higher level. */
// @retail 0x2513fc
int __cdecl matchmaking_compare_level(void const *first, void const *second)
{
	s_matchmaking_player *first_player =
		(s_matchmaking_player *)session_match_get_player_properties(*(long const *)first);
	s_matchmaking_player *second_player =
		(s_matchmaking_player *)session_match_get_player_properties(*(long const *)second);

	if (first_player->displayed_level < second_player->displayed_level)
	{
		return 1;
	}
	return first_player->displayed_level > second_player->displayed_level ? -1 : 0;
}

/* Return match capacity and optionally store the player count. If counts are unavailable,
   return zero and leave players unchanged. Without a playlist, a successful lookup
   writes session capacity through the null minimum pointer. */
static __forceinline long matchmaking_maximum_player_count(long *players)
{
	long maximum = 0;

	return session_matchmaking_get_counts((long)players, (long)&maximum, 0) ? maximum : 0;
}

/* Rebuilds the rows of players. The pane and party limits determine whether the list shows the party or the whole match.
   The final pane can sort the match roster by team, level or both. */
// @retail 0x2514fd
void c_matchmaking_list::update_tree()
{
	long player_count = 0;
	long index_count = 0;
	long indices[MAXIMUM_PLAYERS_PER_SESSION];
	long item_count;
	long pane = matchmaking_screen_get_pane();
	bool has_party_limits = session_hopper_has_party_limits();
	bool has_teams = session_hopper_has_teams();
	long i;

	// the players to show: those of the party during the search, then those of the match. A playlist with party
	// limits keeps showing the party while players gather and wait, until the game pane
	if (pane != _matchmaking_pane_game && (pane < _matchmaking_pane_gathering || has_party_limits))
	{
		long count = session_party_player_count();
		long maximum = matchmaking_maximum_player_count(&player_count);

		item_count = count;
		if (count <= maximum)
		{
			item_count = maximum;
		}

		for (i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if (session_party_has_player(i))
			{
				indices[index_count++] = i;
			}
		}
		for (i = index_count; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
			indices[i] = NONE;
	}
	else
	{
		player_count = session_match_player_count();
		for (i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if (session_match_has_player(i))
			{
				indices[index_count++] = i;
			}
		}
		for (i = index_count; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
			indices[i] = NONE;
		// While players gather, reserve room for a full match when its capacity is known.
		if (pane == _matchmaking_pane_gathering)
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
			// Only playlists with party limits put higher levels first.
			if (pane == _matchmaking_pane_game)
			{
				if (has_party_limits && has_teams)
				{
					qsort(indices, index_count, sizeof(long), matchmaking_compare_team_and_level);
				}
				else if (has_teams)
				{
					qsort(indices, index_count, sizeof(long), matchmaking_compare_team);
				}
				else if (has_party_limits)
				{
					qsort(indices, index_count, sizeof(long), matchmaking_compare_level);
				}
			}
		}
	}
	// The listed players come first. Rows up to player_count then stand for players whom the match counts
	// but the list does not name (_matchmaking_row_unnamed_player). The rest are empty slots.
	record_pool_release_all(data);
	for (i = 0; i < item_count; i++)
	{
		long datum_index = record_pool_allocate(data);

		if (datum_index != NONE)
		{
			s_list_item_record *datums = (s_list_item_record *)data->data;

			if (i < index_count)
			{
				datums[datum_index & k_record_pool_index_mask].item = (short)indices[i];
			}
			else if (i >= player_count)
			{
				datums[datum_index & k_record_pool_index_mask].item = NONE;
			}
			else
			{
				datums[datum_index & k_record_pool_index_mask].item = _matchmaking_row_unnamed_player;
			}
		}
	}
	list_assign_initial_records((c_widget *)this);
	((c_widget *)this)->c_widget::update_tree();
}

// Shows an unnamed player, whom the match counts but the list does not name: a label and an image, no voice icon.
// @retail 0x251703
void show_unnamed_player(c_matchmaking_list *list, c_ui_widget *item)
{
	// The list address keeps the unused argument on the stack as in the original.
	c_matchmaking_list **list_reference = &list;

	c_label_widget_base *text = (c_label_widget_base *)item->find_child(_ui_widget_label,
		_matchmaking_row_unnamed_player_label, false);
	c_ui_widget *slot_image = item->find_child(_ui_widget_group, _matchmaking_row_group, false)->
		find_child(_ui_widget_image, _matchmaking_row_slot_image, false);

	bitmap_widget_set_frame((c_ui_image *)slot_image, _matchmaking_slot_frame_unnamed_player);
	text->is_visible = true;
	text->widget_text_set_from_screen(_text_matchmaking_unnamed_player);
	player_list_item_hide_voice_icon(item);
	s_widget_item contents;
	contents.shows_placeholder = true;
	contents.flags = k_widget_item_has_placeholder_flag;
	widget_item_set_value_range(NONE, &contents);
	widget_populate_item_groups(&contents, item, 1);
}

// Shows the empty slot image without a name or voice icon.
// @retail 0x251778
void show_empty_slot(c_matchmaking_list *list, c_ui_widget *item)
{
	// The list address keeps the unused argument on the stack as in the original.
	c_matchmaking_list **list_reference = &list;
	c_ui_widget *text = item->find_child(_ui_widget_label, _matchmaking_row_unnamed_player_label, false);
	c_ui_widget *slot_image = item->find_child(_ui_widget_group, _matchmaking_row_group, false)->
		find_child(_ui_widget_image, _matchmaking_row_slot_image, false);

	bitmap_widget_set_frame((c_ui_image *)slot_image, _matchmaking_slot_frame_empty);
	text->is_visible = false;
	player_list_item_hide_voice_icon(item);
	s_widget_item contents;
	contents.shows_placeholder = true;
	contents.flags = k_widget_item_has_placeholder_flag;
	widget_item_set_value_range(NONE, &contents);
	widget_populate_item_groups(&contents, item, 1);
}

/* Show the party or match player's name and emblem, or the empty slot image if unavailable.
   During the match countdown, team games show team colors for assigned players. */
// @retail 0x2517e2
void show_player(c_matchmaking_list *list, c_ui_widget *item, long player_index)
{
	// The list address keeps the argument on the stack as in the original.
	c_matchmaking_list **list_reference = &list;
	c_ui_widget *text = item->find_child(_ui_widget_label, _matchmaking_row_unnamed_player_label, false);
	c_ui_widget *row_group = item->find_child(_ui_widget_group, _matchmaking_row_group, false);
	c_ui_widget *slot_image = row_group->find_child(_ui_widget_image, _matchmaking_row_slot_image, false);
	c_ui_widget *player_image = row_group->find_child(_ui_widget_image, _matchmaking_row_player_image, false);
	c_ui_widget *hidden_image = row_group->find_child(_ui_widget_image, _matchmaking_row_image_hidden_for_player, false);
	long pane = matchmaking_screen_get_pane();
	s_matchmaking_player *player;

	text->is_visible = false;
	slot_image->is_visible = false;
	hidden_image->is_visible = false;
	player_image->is_visible = true;
	// The same index can name different party and match players.
	if (pane != _matchmaking_pane_game && (pane < _matchmaking_pane_gathering || session_hopper_has_party_limits()))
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
		s_widget_item contents;

		contents.flags = 0;
		// Use the displayed level for the icon lookup with party limits, NONE otherwise.
		if (session_hopper_has_party_limits())
		{
			widget_item_set_value_range(player->displayed_level, &contents);
		}
		else
		{
			widget_item_set_range(&contents, (short)ui_definition_find_range(NONE));
		}
		memcpy(contents.appearance, player->appearance, sizeof(contents.appearance));
		contents.flags |= k_widget_item_has_appearance_flag;
		contents.display_text = (long)player->name;
		contents.flags |= k_widget_item_has_text_flag;
		contents.color_icon_frame = player->access_level;
		contents.flags |= k_widget_item_has_color_icon_flag;
		// Team games use default colors for unassigned players during countdown.
		if (network_session_manager_get_countdown_seconds() != NONE && session_hopper_has_teams())
		{
			char team = player->team;

			if (team >= 0 && team < k_variant_team_limit)
			{
				contents.team_index = team;
				contents.flags |= k_widget_item_has_team_flag;
				contents.uses_default_colors = false;
				contents.flags |= k_widget_item_has_default_colors_flag;
			}
			else if (team == NONE)
			{
				contents.team_index = NONE;
				contents.flags |= k_widget_item_has_team_flag;
				contents.uses_default_colors = true;
				contents.flags |= k_widget_item_has_default_colors_flag;
			}
		}
		// Nothing jumps to this label.
build:
		widget_populate_item_groups(&contents, item, 1);
		player_list_item_show_voice_icon(item, player_index);
		return;
	}
empty:
	show_empty_slot(list, item);
}

// Shows what the row's record stands for: a listed player, a player whom the list does not name
// (_matchmaking_row_unnamed_player) or an empty slot. A row without a record stays unchanged.
// @retail 0x2516b3
void c_matchmaking_list::bind_item_row(c_ui_widget *item, long unused)
{
	long datum_index = widget_as_list_row(item)->datum_index;

	if (datum_index != NONE)
	{
		long player = ((s_list_item_record *)data->data)[datum_index & k_record_pool_index_mask].item;

		if (player >= 0 && player < MAXIMUM_PLAYERS_PER_SESSION)
		{
			show_player(this, item, player);
		}
		else if (player == _matchmaking_row_unnamed_player)
		{
			show_unnamed_player(this, item);
		}
		else if (player == NONE)
		{
			show_empty_slot(this, item);
		}
	}
}

long network_clock_elapsed(long time);

enum
{
	_text_matchmaking_title_none = 0x1400043a,
	_text_matchmaking_title_inactive = 0x1200043b,
	_text_matchmaking_title_stopped = 0x1300043c,
	_text_matchmaking_title_searching = 0x1300043d,
	_text_matchmaking_title_gathering = 0xe00043e,
	_text_matchmaking_title_joining = 0xc00043f,
	_text_matchmaking_title_starting = 0xd000440,
	_text_matchmaking_title_match_found = 0x16000441
};

// Return the title string ID for the stage stored on the screen, or _string_id_none for an unknown stage.
// The screen reads the stage when it changes panes and can also mark it inactive.
// @retail 0x251bff
long c_matchmaking_screen::get_title()
{
	switch (matchmaking_stage)
	{
	case _matchmaking_stage_none:
		return _text_matchmaking_title_none;
	case _matchmaking_stage_inactive:
		return _text_matchmaking_title_inactive;
	case _matchmaking_stage_stopped:
		return _text_matchmaking_title_stopped;
	case _matchmaking_stage_searching:
		return _text_matchmaking_title_searching;
	case _matchmaking_stage_gathering:
		return _text_matchmaking_title_gathering;
	case _matchmaking_stage_joining:
		return _text_matchmaking_title_joining;
	case _matchmaking_stage_match_ready:
		return _text_matchmaking_title_starting;
	case _matchmaking_stage_starting:
		return _text_matchmaking_title_starting;
	case _matchmaking_stage_match_found:
		return _text_matchmaking_title_match_found;
	}
	return _string_id_none;
}

// Sets the title label to the title of the stored matchmaking stage.
// @retail 0x251c68
void matchmaking_screen_update_title(c_matchmaking_screen *screen)
{
	c_label_widget_base *text = (c_label_widget_base *)screen->find_child(_ui_widget_label, _matchmaking_label_title,
		false);

	if (text)
	{
		text->widget_text_set_from_screen(screen->get_title());
	}
}

/* Confirm leaving matchmaking and return true to close the dialog.
   Suppress the cancellation notice. Only the leader requests a return to the lobby. */
// @retail 0x252150
bool __stdcall matchmaking_leave_confirmed(long controller)
{
	g_matchmaking_leave_confirmed = true;
	network_session_manager_request_matchmaking_stop();
	session_party_return_to_lobby();
	return true;
}

// Return true on the waiting and game panes to close the leave prompt on its next update.
// As in the original, players can reopen it after a minute, but it closes again.
// @retail 0x252166
bool __stdcall matchmaking_leave_dialog_is_outdated(c_ui_screen *screen, long dialog_id)
{
	bool result = false;

	if (matchmaking_screen_get_pane() >= _matchmaking_pane_waiting)
	{
		result = true;
	}
	return result;
}

/* Ask whether to leave matchmaking. If all party players are local, use the next dialog ID,
   _dialog_leave_matchmaking_alone. The waiting and game panes block the prompt for their first minute.
   Without a controller event the question goes to all signed-in players. */
// @retail 0x25217b
void matchmaking_screen_ask_to_leave(c_matchmaking_screen *screen, s_widget_event *event)
{
	bool show_dialog = matchmaking_screen_get_pane() < _matchmaking_pane_waiting ||
		network_clock_elapsed(screen->pane_start_time) >= k_leave_block_milliseconds;
	if (show_dialog)
	{
		long local_player_count = session_party_local_player_count();
		long dialog_id = (session_party_player_count() <= local_player_count) + (long)_dialog_leave_matchmaking;
		long user_flags = event ? 1 << event->controller_index : (short)player_slots_signed_in_mask();

		dialog_choice_show(_window_channel_submenu, dialog_id, k_window_channel_shared_window, user_flags,
			matchmaking_leave_confirmed, 0, matchmaking_leave_dialog_is_outdated);
	}
	else
	{
		ui_play_sound(_ui_sound_error);
	}
}

// Handle matchmaking controls and return true if this screen or a parent consumes the event.
// B and Back request a leave prompt. The waiting and game panes swallow Y.
// @retail 0x251afa
bool c_matchmaking_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			matchmaking_screen_ask_to_leave(this, event);
			return true;
		case _gamepad_button_y:
			if (matchmaking_screen_get_pane() >= _matchmaking_pane_waiting)
			{
				return true;
			}
			break;
		}
	}
	return c_ui_screen::on_event(event);
}

/* Show the variant's game type icon. Unknown types use the no-game-type frame. */
// @retail 0x250a43
void game_variant_show_type_icon(s_game_variant *variant, c_ui_widget *bitmap)
{
	short frame;

	switch (variant->engine_type)
	{
	case _match_engine_capture_the_flag:
		frame = _game_type_row_capture_the_flag;
		break;
	case _match_engine_slayer:
		frame = _game_type_row_slayer;
		break;
	case _match_engine_oddball:
		frame = _game_type_row_oddball;
		break;
	case _match_engine_king_of_the_hill:
		frame = _game_type_row_king_of_the_hill;
		break;
	case _match_engine_juggernaut:
		frame = _game_type_row_juggernaut;
		break;
	case _match_engine_territories:
		frame = _game_type_row_territories;
		break;
	case _match_engine_assault:
		frame = _game_type_row_assault;
		break;
	default:
		frame = _game_type_icon_none;
		break;
	}
	if (bitmap)
	{
		bitmap_widget_set_frame((c_ui_image *)bitmap, frame);
		bitmap->is_visible = true;
	}
}

/* Close the shared profile, account selection or passcode screen during the countdown
   or while the game starts or runs. Request closure and play the error sound only once
   while these conditions hold. */
// @retail 0x250eb7
void c_session_lobby_screen::close_settings_screens()
{
	if (session_lobby_is_counting_down_starting_or_playing() &&
		((byte)window_manager_is_current_screen(_window_channel_submenu, k_window_channel_shared_window,
			_screen_profile_mode) ||
		(byte)window_manager_is_current_screen(_window_channel_submenu, k_window_channel_shared_window,
			_screen_choose_account) ||
		(byte)window_manager_is_current_screen(_window_channel_submenu, k_window_channel_shared_window,
			_screen_passcode)))
	{
		if (!closed_settings_screens)
		{
			window_manager_close_screen(_window_channel_submenu, k_window_channel_shared_window, _screen_profile_mode);
			window_manager_close_screen(_window_channel_submenu, k_window_channel_shared_window,
				_screen_choose_account);
			window_manager_close_screen(_window_channel_submenu, k_window_channel_shared_window, _screen_passcode);
			ui_play_sound(_ui_sound_error);
			closed_settings_screens = true;
		}
	}
	else
	{
		closed_settings_screens = false;
	}
}

// Open or close the team selector. An open selector can hold NONE, the choice to play without a team.
// In custom team games, opening copies the player's team.
// Without a party player, the choice resets to NONE and the selector stays closed.
// In custom team games, closing saves the team locally and tries to send it to the party.
// To cancel, discard the choice without calling this function.
// @retail 0x250cda
void c_session_lobby_screen::set_team_choice_open(long controller, bool open)
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();

	if (open)
	{
		if ((byte)session_lobby_is_team_game(variant))
		{
			long player = session_party_find_controller_player(controller);

			if (player != NONE)
			{
				teams[controller].team = ((s_matchmaking_player *)session_party_get_player_properties(player))->team;
				teams[controller].is_selector_open = true;
			}
			else
			{
				teams[controller].team = NONE;
				teams[controller].is_selector_open = false;
			}
		}
	}
	else
	{
		teams[controller].is_selector_open = false;
		if ((byte)session_lobby_is_team_game(variant))
		{
			// Save the team locally even without a session user. s_player_slot_view names the slot's fields.
			((s_player_slot_view *)g_player_slots)[controller].team = teams[controller].team;
			player_slot_send_session_record(controller);
		}
	}
}

/* Moves a player's pending team choice by delta. The selector wraps at the map's team limit. If the variant
   allows players without a team, NONE comes just before the first team. */
// @retail 0x250d5c
void c_session_lobby_screen::change_team(long controller, long delta)
{
	if (teams[controller].is_selector_open)
	{
		short *team = &teams[controller].team;
		long value = *team + delta;
		long count = session_lobby_get_maximum_teams();
		s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();
		long minimum = 0;

		if (variant && TEST_FIELD_BIT(variant->allows_no_team))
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

// Close local team selectors and fit choices to the team count when team selection
// becomes available or unavailable. A limit change alone has no effect.
// Team games default to eight teams. Save the choices only when selection is available.
// @retail 0x250f3a
void c_session_lobby_screen::reset_teams_on_game_change(s_game_variant *variant)
{
	if (was_team_game != (byte)session_lobby_is_team_game(variant))
	{
		long index = 0;

		do
		{
			long team_count = 1;

			if (variant && (variant->rule_flags & k_variant_teams_flag))
			{
				team_count = k_variant_team_limit;
				if (variant->team_limit)
				{
					team_count = variant->team_limit;
				}
			}
			teams[index].team = (short)(player_slot_get_team(index) % team_count);
			set_team_choice_open(index, false);
			index = player_slot_iterate_next(index);
		}
		while (index != NONE);
	}
	was_team_game = (byte)session_lobby_is_team_game(variant);
}

enum { k_lobby_status_code_milliseconds = 3000 };

/* Show once why matchmaking ended, in a dialog for the failure or cancellation.
   After three seconds the leader tries to clear the status, even if a confirmed
   departure suppresses the cancellation dialog. */
// @retail 0x250804
void c_session_lobby_screen::show_matchmaking_status()
{
	long status = network_session_manager_get_lobby_status_code();
	dword shown_time = status_shown_time;

	if (!shown_time)
	{
		long dialog;

		switch (status)
		{
		case _matchmaking_status_none:
		case _matchmaking_status_match_started:
		case _matchmaking_status_running:
			dialog = NONE;
			break;
		case _matchmaking_status_stopped:
			dialog = _dialog_matchmaking_cancelled;
			break;
		case _matchmaking_status_map_copy_failed:
			dialog = _dialog_matchmaking_map_copy_failed;
			break;
		case _matchmaking_status_party_changed:
		case _matchmaking_status_match_host_lost:
		case _matchmaking_status_party_host_changed:
			dialog = _dialog_matchmaking_party_changed;
			break;
		default:
			dialog = _dialog_matchmaking_failed;
			break;
		}
		if (dialog != NONE)
		{
			if (dialog != _dialog_matchmaking_cancelled || !g_matchmaking_leave_confirmed)
			{
				dialog_ok_show(_window_channel_submenu, dialog, k_window_channel_shared_window, user_flags, 0, 0);
			}
			status_shown_time = g_window_manager_time_ms;
		}
	}
	else if (network_session_manager_is_leader() && status &&
		g_window_manager_time_ms - shown_time >= k_lobby_status_code_milliseconds)
	{
		network_session_manager_clear_lobby_status_code(0);
	}
}

/* Update the countdown and play a sound when the display changes to 3, 2, 1 or 0 seconds.
   countdown_seconds is NONE without a countdown.
   A starting or running game counts as zero. Unless the lobby is loading the map, ready or counting down,
   the leader tries to stop the timer through the first local controller with a session user. */
// @retail 0x250a8b
void c_session_lobby_screen::update_countdown(bool leads_party)
{
	if (session_lobby_is_counting_down_starting_or_playing())
	{
		long previous_seconds = countdown_seconds;

		countdown_seconds = session_lobby_countdown_seconds();
		if (countdown_seconds >= 0 && countdown_seconds <= k_countdown_least_seconds && countdown_seconds != previous_seconds)
		{
			ui_play_sound(_ui_sound_countdown);
			if (countdown_seconds == k_countdown_least_seconds)
			{
				three_seconds_left_time = g_window_manager_time_ms;
			}
		}
	}
	else
	{
		countdown_seconds = NONE;
	}
	if (leads_party)
	{
		long status = session_lobby_get_status(NULL);

		if (status != _lobby_status_loading_map && (status <= _lobby_status_waiting_for_leader ||
			status > _lobby_status_counting_down))
		{
			for (long controller = 0; controller != NONE; controller = player_slot_iterate_next(controller))
			{
				// The sign-in view names the long at the start of the slot's session data.
				if (((s_player_slot_sign_in_view *)g_player_slots)[controller].session_user_index != NONE)
				{
					session_lobby_stop_or_restart_countdown(controller);
					break;
				}
			}
		}
	}
}

/* Request a countdown start or, above three seconds, one second less.
   Only the leader can start a ready game. Failed requests sound an error only
   outside the countdown, game startup and play. */
// @retail 0x25106c
void session_lobby_start_countdown(long controller)
{
	// In both cases the original counts the machines and drops the result.
	if (session_lobby_is_counting_down_starting_or_playing())
	{
		session_party_machine_count();
		session_lobby_advance_countdown(controller, k_countdown_restart_seconds, k_countdown_least_seconds);
	}
	else
	{
		session_party_machine_count();
		if (!session_lobby_advance_countdown(controller, k_countdown_restart_seconds, k_countdown_least_seconds))
		{
			ui_play_sound(_ui_sound_error);
		}
	}
}

/* The two buttons of the lobby. */
enum
{
	_lobby_button_start = 0,
	_lobby_button_settings
};

// Handles the leader's choice to start the countdown or open settings while the party is in the lobby.
// Opening settings requests a countdown interruption and an update to the leader's editing status.
// @retail 0x250fb3
void c_session_lobby_screen::handle_lobby_choice(s_widget_event_header **controller, long *button_index)
{
	/* Taking the controller's address matches the original's code. */
	s_widget_event_header ***controller_reference = &controller;
	long controller_index = (*controller)->controller_index;
	if (TEST_FIELD_BIT(g_player_slots[controller_index].signed_in) &&
		network_session_manager_is_leader())
	{
		if (teams[controller_index].is_selector_open)
			set_team_choice_open(controller_index, false);
		if (network_session_interface_local_is_lobby_leader())
		{
			switch ((short)*button_index)
			{
			case _lobby_button_start:
				if (session_lobby_get_status(NULL) == _lobby_status_ready)
					session_lobby_start_countdown((*controller)->controller_index);
				break;
			case _lobby_button_settings:
			{
				s_screen_parameters parameters;
				parameters.unused0c = 0;
				session_leader_set_editing(true);
				session_lobby_stop_or_restart_countdown((*controller)->controller_index);
				screen_parameters_initialize(&parameters, 0, 0,
					1 << (*controller)->controller_index, _window_channel_submenu, k_window_channel_shared_window,
					(long)squad_settings_screen_load);
				parameters.load(&parameters);
				break;
			}
			}
		}
	}
}

// Handle lobby controls and return true if this screen or its base consumes the event.
// Consume input without an active party or with an open or queued screen on the regular dialog channel.
// B or Back cancels a team choice first.
// Requests to shorten the countdown or show results still pass to the base screen.
// @retail 0x250b1e
bool c_session_lobby_screen::on_event(s_widget_event *event)
{
	bool result = false;

	if (!network_session_manager_has_active_party() || window_manager_channel_in_use(_window_channel_dialog))
	{
		result = true;
		goto done;
	}
	else
	{
		long controller = event->controller_index;

		if (TEST_FIELD_BIT(g_player_slots[controller].signed_in))
		{
			switch (event->type)
			{
			// left and right change the team that the player is choosing
			case _widget_event_left:
				if (teams[controller].is_selector_open)
				{
					change_team(controller, -1);
					result = true;
				}
				break;
			case _widget_event_right:
				if (teams[controller].is_selector_open)
				{
					change_team(controller, 1);
					result = true;
				}
				break;
			case _widget_event_button:
				switch (event->param)
				{
				// Confirm the team choice or ask to shorten the countdown.
				case _gamepad_button_a:
				case _gamepad_button_start:
					if (teams[controller].is_selector_open)
					{
						set_team_choice_open(controller, false);
						result = true;
					}
					else if (session_lobby_is_counting_down_starting_or_playing())
					{
						session_lobby_start_countdown(event->controller_index);
					}
					break;
				case _gamepad_button_b:
				case _gamepad_button_back:
					if (teams[controller].is_selector_open)
					{
						teams[event->controller_index].is_selector_open = false;
						teams[event->controller_index].team = NONE;
					}
					else if (network_session_manager_is_leader() && session_lobby_is_counting_down_starting_or_playing())
					{
						session_lobby_stop_or_restart_countdown(event->controller_index);
					}
					else
					{
						session_lobby_back_pressed(event->controller_index);
					}
					result = true;
					break;
				// X confirms a team choice or tries to open the selector unless a request to stop or delay
				// the countdown succeeds.
				case _gamepad_button_x:
					if (teams[controller].is_selector_open)
					{
						result = true;
						set_team_choice_open(controller, false);
					}
					else
					{
						if (session_lobby_is_counting_down_starting_or_playing())
						{
							// The original drops this count too.
							session_party_machine_count();
							if (session_lobby_interrupt_countdown(event->controller_index, k_countdown_restart_seconds))
							{
								result = true;
								break;
							}
						}
						set_team_choice_open(event->controller_index, true);
						result = true;
					}
					break;
				case _gamepad_button_white:
					postgame_lobby_show_last_game_results(controller);
					break;
				}
				break;
			}
		}
		// In the lobby, A or Start requests sign-in on a free controller if the party has fewer than 16 players,
		// the lobby shows no countdown and the game is neither starting nor running.
		// A lower game limit does not affect this check.
		else
		{
			if (event->type == _widget_event_button && (event->param == _gamepad_button_a ||
				event->param == _gamepad_button_start))
			{
				if (session_party_free_slots() > 0 && !session_lobby_is_counting_down_starting_or_playing() &&
					session_lobby_get_menu_state() == _session_menu_lobby)
				{
					bool online = online_is_logged_on();

					player_slot_open_profile_screen(event->controller_index, online);
				}
				else
				{
					ui_play_sound(_ui_sound_error);
				}
			}
			result = true;
		}
	}
	if (!result)
	{
		result = c_ui_screen::on_event(event);
	}
done:
	return result;
}

/* The bitmap tag of the lobby's screen definition that holds the pictures of the difficulties. */
enum { _lobby_bitmap_difficulties = 0 };

/* Show the campaign difficulty if known and the results label if saved scores include players. */
// @retail 0x2503c0
void session_lobby_screen_update_campaign_info(c_ui_widget *screen)
{
	c_ui_widget *results_text = screen->find_child(_ui_widget_label, _lobby_label_last_results_in_campaign, false);
	c_ui_widget *bitmap = screen->find_child(_ui_widget_image, _lobby_image_game, false);

	if (results_text)
	{
		results_text->is_visible = g_postgame_player_count > 0;
	}
	if (bitmap)
	{
		long index;

		switch (network_session_interface_get_campaign_difficulty())
		{
		case _game_difficulty_easy:
			index = _game_difficulty_easy;
			break;
		case _game_difficulty_normal:
			index = _game_difficulty_normal;
			break;
		case _game_difficulty_heroic:
			index = _game_difficulty_heroic;
			break;
		case _game_difficulty_legendary:
			index = _game_difficulty_legendary;
			break;
		default:
			return;
		}
		bitmap_widget_set_screen_bitmap(_lobby_bitmap_difficulties, (c_ui_image *)bitmap, index);
	}
}

/* Show the selected level or map picture. Matchmaking and missing bitmaps use the default.
   A missing selection or level entry leaves the picture unchanged. */
// @retail 0x250332
void session_lobby_screen_update_map_image(c_ui_widget *screen)
{
	if (session_lobby_is_matchmaking())
	{
		c_ui_widget *bitmap = screen->find_child(_ui_widget_image, _lobby_image_map, false);

		if (bitmap)
		{
			bitmap_widget_set_bitmap((c_ui_image *)bitmap, 0);
		}
	}
	else
	{
		long map_id;
		long campaign_id;

		if (session_lobby_get_map(&campaign_id, &map_id))
		{
			long bitmap_tag_index;
			c_ui_widget *bitmap;

			if (session_lobby_is_campaign())
			{
				s_campaign_level_entry *entry = level_find_campaign_definition(map_id);

				if (!entry)
				{
					return;
				}
				bitmap_tag_index = entry->picture.tag_index;
			}
			else
			{
				s_multiplayer_level_entry *entry = level_find_multiplayer_map(map_id);

				if (!entry)
				{
					return;
				}
				bitmap_tag_index = entry->picture.tag_index;
			}
			bitmap = screen->find_child(_ui_widget_image, _lobby_image_map, false);
			if (bitmap)
			{
				bitmap_widget_set_bitmap((c_ui_image *)bitmap, bitmap_tag_get_bitmap(bitmap_tag_index, 0));
			}
		}
	}
}

/* The hints for a party that is still alone, in the block of texts of the lobby's screen definition. */
enum
{
	k_lobby_alone_hint_block = 1,
	_lobby_hint_closed = 0,
	_lobby_hint_invite_only,
	_lobby_hint_open,
	_lobby_hint_open_matchmaking
};

/* Show a hint by privacy and lobby mode for Xbox Live parties reporting at most one machine.
   An unknown pane leaves the hint unchanged. */
// @retail 0x2508a8
void c_session_lobby_screen::update_alone_hint_text()
{
	long index;

	switch (current_pane)
	{
	case _lobby_pane_custom_game:
		index = _lobby_label_alone_in_custom_game;
		break;
	case _lobby_pane_campaign:
		index = _lobby_label_alone_in_campaign;
		break;
	case _lobby_pane_matchmaking:
		index = _lobby_label_alone_in_matchmaking;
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
			long privacy = session_lobby_get_privacy();
			if (privacy == _lobby_privacy_closed)
				widget_text_show_block_string(k_lobby_alone_hint_block, _lobby_hint_closed, text);
			else if (privacy == _lobby_privacy_invite_only)
				widget_text_show_block_string(k_lobby_alone_hint_block, _lobby_hint_invite_only, text);
			else if (session_lobby_get_mode() != _lobby_mode_matchmaking)
				widget_text_show_block_string(k_lobby_alone_hint_block, _lobby_hint_open, text);
			else
				widget_text_show_block_string(k_lobby_alone_hint_block, _lobby_hint_open_matchmaking, text);
		}
	}
}

/* What the lobby shows of its players, one item for each row. */
struct s_player_widget_items
{
	s_widget_item items[MAXIMUM_PLAYERS_PER_SESSION];

	s_player_widget_items();
};

// Constructs one widget item for each player slot.
// @retail 0x2507c3
s_player_widget_items::s_player_widget_items()
{
}

/* Each lobby slot has two labels and two images. The campaign's pane has its labels five places earlier. */
enum
{
	k_first_slot_name_label = 13,
	k_first_slot_name_label_in_campaign = 8,
	k_first_slot_team_label = 29,
	k_first_slot_team_label_in_campaign = 24,
	k_first_slot_image = 5,
	k_first_slot_voice_image = 21
};

// Finds the labels and images for one lobby slot. An unknown pane gives NONE for all four.
static __forceinline void lobby_slot_widget_indices(short pane, long slot, short *team_label, short *name_label,
	short *image, short *voice_image)
{
	switch (pane)
	{
	case _lobby_pane_campaign:
		*team_label = slot + k_first_slot_team_label_in_campaign;
		*name_label = slot + k_first_slot_name_label_in_campaign;
		*image = slot + k_first_slot_image;
		*voice_image = slot + k_first_slot_voice_image;
		break;
	case _lobby_pane_custom_game:
		*team_label = slot + k_first_slot_team_label;
		*name_label = slot + k_first_slot_name_label;
		*image = slot + k_first_slot_image;
		*voice_image = slot + k_first_slot_voice_image;
		break;
	case _lobby_pane_matchmaking:
		*team_label = slot + k_first_slot_team_label;
		*name_label = slot + k_first_slot_name_label;
		*image = slot + k_first_slot_image;
		*voice_image = slot + k_first_slot_voice_image;
		break;
	default:
		*team_label = NONE;
		*name_label = NONE;
		*image = NONE;
		*voice_image = NONE;
		break;
	}
}

/* Returns the controller of this party player, 0 through 3, or NONE for a player on another machine. */
static __forceinline long local_player_find(long const *player_index_by_controller, long player)
{
	for (long i = 0; i < k_player_slot_count; i++)
	{
		if (player == player_index_by_controller[i])
		{
			return i;
		}
	}
	return NONE;
}

enum
{
	_text_choose_team_0 = 0x500020e,
	_text_choose_team_1 = 0x500020f,
	_text_choose_team_2 = 0x5000210,
	_text_choose_team_3 = 0x5000211,
	_text_choose_team_4 = 0x5000212,
	_text_choose_team_5 = 0x5000213,
	_text_choose_team_6 = 0x5000214,
	_text_choose_team_7 = 0x5000215
};

/* Show each player's name, level, emblem and voice icon in the order given by players.
   Custom team games use team colors. A pending local choice overrides the team and replaces
   the player's name with the team name or no-team label. Hide unused rows or all rows if lobby_mode is NONE. */
// @retail 0x25042d
void session_lobby_screen_update_player_list(c_session_lobby_screen *screen, long lobby_mode, s_game_variant *variant,
	long *players, long *player_index_by_controller, long count)
{
	long shown_count = count;
	// Campaign rows use the player's appearance even when the variant has team colors.
	bool is_campaign = session_lobby_is_campaign();
	short voice_image;

	if (lobby_mode != NONE)
	{
		// Build each player's row from the name, level and appearance.
		s_player_widget_items list;

		for (long i = 0; i < count; i++)
		{
			s_widget_item *item = &list.items[i];
			s_matchmaking_player *player = (s_matchmaking_player *)session_party_get_player_properties(players[i]);
			long controller;

			item->flags = 0;
			item->display_text = (long)player->name;
			item->flags |= k_widget_item_has_text_flag;
			widget_item_set_value_range(player->displayed_level, item);
			memcpy(item->appearance, player->appearance, sizeof(item->appearance));
			item->flags |= k_widget_item_has_appearance_flag;
			item->color_icon_frame = player->access_level;
			item->flags |= k_widget_item_has_color_icon_flag;
			if (!session_lobby_is_matchmaking() && !is_campaign && variant && TEST_FIELD_BIT(variant->teams_enabled))
			{
				char team = player->team;

				if (team >= 0 && team < k_variant_team_limit)
				{
					item->team_index = team;
					item->uses_default_colors = false;
					item->flags |= k_widget_item_has_team_flag | k_widget_item_has_default_colors_flag;
				}
				else if (team == NONE)
				{
					item->team_index = NONE;
					item->uses_default_colors = true;
					item->flags |= k_widget_item_has_team_flag | k_widget_item_has_default_colors_flag;
				}
			}
			// a team that a player of this machine is choosing
			for (controller = 0; controller < k_player_slot_count; controller++)
			{
				if (players[i] == player_index_by_controller[controller])
				{
					if (screen->teams[controller].is_selector_open)
					{
						short team = screen->teams[controller].team;
						long name;

						item->team_index = team;
						item->uses_default_colors = team == NONE;
						item->flags |= k_widget_item_has_team_flag | k_widget_item_has_default_colors_flag;
						// Choosing no team has its own label.
						switch (team)
						{
						case 0:
							name = _text_choose_team_0;
							break;
						case 1:
							name = _text_choose_team_1;
							break;
						case 2:
							name = _text_choose_team_2;
							break;
						case 3:
							name = _text_choose_team_3;
							break;
						case 4:
							name = _text_choose_team_4;
							break;
						case 5:
							name = _text_choose_team_5;
							break;
						case 6:
							name = _text_choose_team_6;
							break;
						case 7:
							name = _text_choose_team_7;
							break;
						case NONE:
							name = _text_no_team;
							break;
						default:
							name = _string_id_none;
							break;
						}
						item->text_string_id = name;
						item->flags |= k_widget_item_has_text_id_flag;
					}
					break;
				}
			}
		}
		widget_populate_item_groups(list.items, screen, count);
	}
	else
	{
		// NONE hides even occupied slots.
		widget_populate_item_groups(NULL, screen, 0);
		shown_count = 0;
	}

	// Of each occupied slot's separate widgets, show only the voice icon.
	for (long i = 0; i < shown_count; i++)
	{
		s_matchmaking_player *player = (s_matchmaking_player *)session_party_get_player_properties(players[i]);
		short team_label;
		short name_label;
		short image;
		long team_index = NONE;
		bool use_default_colors = false;
		color3f colors[k_appearance_color_count];
		long controller;
		c_ui_widget *widget;

		controller = local_player_find(player_index_by_controller, players[i]);
		lobby_slot_widget_indices(screen->current_pane, i, &team_label, &name_label, &image, &voice_image);
		if (!is_campaign && variant && TEST_FIELD_BIT(variant->teams_enabled))
		{
			char team = player->team;

			if (team >= 0 && team < k_variant_team_limit)
			{
				team_index = team;
				use_default_colors = team_index == NONE;
			}
		}
		// The original looks up the controller and computes the colors even though neither result is used.
		player_get_appearance_colors(team_index, use_default_colors, (s_player_appearance const *)player->appearance, colors);
		widget = screen->find_text(team_label);
		if (widget)
		{
			widget->is_visible = false;
		}
		widget = screen->find_text(name_label);
		if (widget)
		{
			widget->is_visible = false;
		}
		widget = screen->find_bitmap(image);
		if (widget)
		{
			widget->is_visible = false;
		}
		// The voice icon distinguishes silence from being unable to speak.
		widget = screen->find_bitmap(voice_image);
		if (widget)
		{
			short frame;

			if (voice_player_can_talk(players[i]))
			{
				// False gives _voice_icon_speaking, true _voice_icon_silent.
				frame = !voice_player_is_speaking(players[i]);
			}
			else
			{
				frame = _voice_icon_cannot_speak;
			}
			bitmap_widget_set_frame((c_ui_image *)widget, frame);
			widget->is_visible = true;
		}
	}
	// hides the slots without a player
	for (long j = shown_count; j < MAXIMUM_PLAYERS_PER_SESSION; j++)
	{
		short team_label;
		short name_label;
		short image;

		lobby_slot_widget_indices(screen->current_pane, j, &team_label, &name_label, &image, &voice_image);
		screen->set_child_visible(_ui_widget_label, team_label, false);
		screen->set_child_visible(_ui_widget_label, name_label, false);
		screen->set_child_visible(_ui_widget_image, image, false);
		screen->set_child_visible(_ui_widget_image, voice_image, false);
		screen->set_child_visible(_ui_widget_emblem, (short)j, false);
	}
}

/* Shows the selected multiplayer map's picture if the map is listed. Otherwise keeps the current picture. */
// @retail 0x2520ff
void matchmaking_screen_update_map_image(c_ui_widget *screen)
{
	long map_id;
	long campaign_id;

	if (session_lobby_get_map(&campaign_id, &map_id))
	{
		s_multiplayer_level_entry *entry = level_find_multiplayer_map(map_id);

		if (entry)
		{
			// The original reads the picture index before looking for the image widget.
			long bitmap_tag_index = *(long const volatile *)&entry->picture.tag_index;
			c_ui_widget *bitmap = screen->find_child(_ui_widget_image, _matchmaking_image_map, false);

			if (bitmap)
			{
				bitmap_widget_set_bitmap((c_ui_image *)bitmap, bitmap_tag_get_bitmap(bitmap_tag_index, 0));
			}
		}
	}
}

/* Returns the description of the focused squad, or NULL for no focus, a create row, a missing result or an
   invalid player count. */
// @retail 0x2530a4
s_session_description *network_squad_list_get_focused(c_squad_browser_list *list)
{
	s_session_description *result = 0;
	long datum_index = list->get_focused_datum();

	if (datum_index != NONE)
	{
		s_network_squad_datum *datum =
			&((s_network_squad_datum *)list->data->data)[datum_index & k_record_pool_index_mask];

		if (!datum->create)
		{
			long index = datum->index;

			if (index != NONE && session_search_menu_has_result(index))
			{
				result = (s_session_description *)session_search_menu_get_description(index);
			}
		}
	}
	return result;
}

/* Tells whether the browser has no rows at all. The row for creating a squad counts as an item even when no other
   machines have replied. */
// @retail 0x252b5e
bool network_squad_list_is_empty(c_squad_browser_list *list)
{
	return !list->data || !list->data->actual_count;
}

// Release the browser's share of the session search if requested and dispose of the screen.
// @retail 0x253319
void c_network_squad_browser_screen::dispose()
{
	if (has_requested_search)
	{
		session_search_menu_close();
		has_requested_search = false;
	}
	c_ui_widget::dispose();
}

// Handle browser controls and return true when the screen consumes the event.
// B or Back returns to the four-player sign-in screen, reopening it in System Link mode if necessary.
// The base screen handles other events.
// @retail 0x2536a6
bool c_network_squad_browser_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			long channel = get_window_channel();
			long index = get_window_slot();

			if (!window_manager_return_to_screen(channel, index, _screen_signin))
			{
				s_screen_parameters parameters;

				parameters.unused0c = 0;
				screen_parameters_initialize(&parameters,
					k_screen_is_return_flag | k_screen_skips_history_flag | k_screen_clears_history_flag, 0,
					1 << event->controller_index, channel, index, (long)signin_screen_load_system_link);
				parameters.load(&parameters);
			}
			return true;
		}
	}
	return c_ui_screen::on_event(event);
}

// Request the session search, enable search updates in the list and preload multiplayer map previews.
// Request the search only once for this browser.
// @retail 0x25329b
void c_network_squad_browser_screen::on_loaded()
{
	if (!has_requested_search)
	{
		session_search_menu_open(is_online);
		has_requested_search = true;
	}
	list.searching = true;
	set_user_flags(player_slots_signed_in_mask());

	s_list_item_iterator iterator;

	iterator.iterator.data = level_get_multiplayer_list();
	iterator.iterator.index = NONE;
	iterator.iterator.datum_index = NONE;
	while (list_item_iterator_next(&iterator))
	{
		s_multiplayer_level_entry *entry = level_find_multiplayer_map(((s_level_datum *)iterator.item)->map_id);

		if (entry && entry->picture.tag_index != NONE)
		{
			ui_preload_bitmap_group(entry->picture.tag_index);
		}
	}
	c_ui_screen::on_loaded();
}

// Give the preview row a pointer to the player's name.
// The flags tell the row which details the browser has set.
PRIVATE inline void squad_item_set_name(s_widget_item *item, word const *name)
{
	item->flags |= k_widget_item_has_text_flag;
	item->display_text = (long)name;
}

// Copies the player's appearance into the preview row.
PRIVATE inline void squad_item_set_appearance(s_widget_item *item, dword const *appearance)
{
	item->flags |= k_widget_item_has_appearance_flag;
	memcpy(item->appearance, appearance, sizeof(item->appearance));
}

// Sets the team shown in the player's preview row.
PRIVATE inline void squad_item_set_team(s_widget_item *item, short team)
{
	item->flags |= k_widget_item_has_team_flag;
	item->team_index = team;
}

/* The labels and the images of the preview. Each player has one of both, from these on. */
enum
{
	_browser_label_game_type = 2,
	_browser_label_map = 3,
	k_first_browser_player_label = 4,
	_browser_image_map = 1,
	_browser_image_game_type = 4,
	k_first_browser_player_image = 5
};

/* Preview the focused squad's players and map. Game type zero shows campaign difficulty.
   Stop the shared search and discard its results while closing, joining a party
   or in a party we have not begun to leave. */
// @retail 0x253339
void c_network_squad_browser_screen::update_tree()
{
	s_session_description *squad = network_squad_list_get_focused(&list);
	bool has_multiplayer_game_type = squad && squad->engine_type;
	c_ui_widget *text;
	c_ui_widget *bitmap;
	long i;

	// the players
	if (squad)
	{
		/* The separate constructor call matches the original's code. */
#pragma inline_depth(0)
		s_widget_item items[k_session_description_maximum_players];
#pragma inline_depth()

		for (i = 0; i < squad->player_count; i++)
		{
			squad_item_set_name(&items[i], (word const *)squad->player_names[i]);
			if (has_multiplayer_game_type)
			{
				squad_item_set_appearance(&items[i], (dword const *)&squad->player_appearances[i]);
				if (squad->teams)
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

	// the game type or the campaign, with an icon of the type or of the difficulty
	text = find_text(_browser_label_game_type);
	bitmap = find_child(_ui_widget_image, _browser_image_game_type, false);
	if (text)
	{
		long string_handle;

		if (squad)
		{
			if (has_multiplayer_game_type)
			{
				switch (squad->engine_type)
				{
				case _match_engine_capture_the_flag:
					string_handle = _match_engine_label_capture_the_flag;
					break;
				case _match_engine_slayer:
					string_handle = _match_engine_label_slayer;
					break;
				case _match_engine_oddball:
					string_handle = _match_engine_label_oddball;
					break;
				case _match_engine_king_of_the_hill:
					string_handle = _match_engine_label_king_short;
					break;
				case _match_engine_juggernaut:
					string_handle = _match_engine_label_juggernaut;
					break;
				case _match_engine_territories:
					string_handle = _match_engine_label_territories;
					break;
				case _match_engine_assault:
					string_handle = _match_engine_label_assault;
					break;
				default:
					string_handle = _text_browser_unknown;
					break;
				}
			}
			else
			{
				string_handle = _text_cooperative_campaign;
			}
		}
		else
		{
			// Create Squad counts as a row even when nobody replies.
			string_handle = network_squad_list_is_empty(&list) ? _text_browser_nothing_found : _text_browser_unknown;
		}
		((c_label_widget_base *)text)->widget_text_set_from_screen(string_handle);
	}
	// Multiplayer icons follow menu order, which differs from game type numbers.
	if (bitmap)
	{
		short frame = _game_type_icon_none;

		if (squad)
		{
			if (has_multiplayer_game_type)
			{
				switch (squad->engine_type)
				{
				case _match_engine_capture_the_flag:
					frame = _game_type_row_capture_the_flag;
					break;
				case _match_engine_slayer:
					frame = _game_type_row_slayer;
					break;
				case _match_engine_oddball:
					frame = _game_type_row_oddball;
					break;
				case _match_engine_king_of_the_hill:
					frame = _game_type_row_king_of_the_hill;
					break;
				case _match_engine_juggernaut:
					frame = _game_type_row_juggernaut;
					break;
				case _match_engine_territories:
					frame = _game_type_row_territories;
					break;
				case _match_engine_assault:
					frame = _game_type_row_assault;
					break;
				}
				bitmap_widget_set_frame((c_ui_image *)bitmap, frame);
			}
			else
			{
				// Campaign difficulty doubles as the icon frame.
				switch (squad->difficulty)
				{
				case _game_difficulty_easy:
					frame = _game_difficulty_easy;
					break;
				case _game_difficulty_normal:
					frame = _game_difficulty_normal;
					break;
				case _game_difficulty_legendary:
					frame = _game_difficulty_legendary;
					break;
				case _game_difficulty_heroic:
					frame = _game_difficulty_heroic;
					break;
				}
				bitmap_widget_set_frame((c_ui_image *)bitmap, frame);
			}
		}
		else
		{
			bitmap_widget_set_frame((c_ui_image *)bitmap, frame);
		}
	}

	// the name and the picture of the map
	text = find_text(_browser_label_map);
	bitmap = find_child(_ui_widget_image, _browser_image_map, false);
	if (text)
	{
		if (squad)
		{
			if (has_multiplayer_game_type)
			{
				s_multiplayer_level_entry *entry = level_find_multiplayer_map(squad->map_id);

				if (!entry)
				{
					goto no_map_name;
				}
				wchar_t *name = level_get_multiplayer_name(entry);

				text->widget_get_text()->set_text((word *)name);
			}
			else
			{
				s_campaign_level_entry *entry = level_find_campaign_definition(squad->map_id);

				if (!entry)
				{
					goto no_map_name;
				}
				wchar_t *name = level_get_campaign_name(entry);

				text->widget_get_text()->set_text((word *)name);
			}
		}
		else
		{
		no_map_name:
			((c_label_widget_base *)text)->widget_text_set_from_screen(_text_browser_unknown);
		}
	}
	if (bitmap)
	{
		// The widget's own picture, which zero restores, stands in for no squad or an unknown map.
		bitmap_widget_set_bitmap((c_ui_image *)bitmap, 0);
		if (squad)
		{
			if (squad->engine_type)
			{
				s_multiplayer_level_entry *entry = level_find_multiplayer_map(squad->map_id);

				if (entry)
				{
					bitmap_widget_set_bitmap((c_ui_image *)bitmap, bitmap_tag_get_bitmap(entry->picture.tag_index, 0));
				}
			}
			else
			{
				s_campaign_level_entry *entry = level_find_campaign_definition(squad->map_id);

				if (entry)
				{
					bitmap_widget_set_bitmap((c_ui_image *)bitmap, bitmap_tag_get_bitmap(entry->picture.tag_index, 0));
				}
			}
		}
	}
	// the names of the players once more, one below the other
	for (i = 0; i < NUMBEROF(squad->player_names); i++)
	{
		text = find_child(_ui_widget_label, (short)(i + k_first_browser_player_label), false);
		bitmap = find_child(_ui_widget_image, (short)(i + k_first_browser_player_image), false);
		if (text)
		{
			if (squad)
			{
				if (i < squad->player_count)
				{
					text->is_visible = true;
					text->widget_get_text()->set_text((word *)squad->player_names[i]);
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
	// whether the search goes on
	bool searching = true;

	if (ANIMATION_FLAG(animation, _animation_closing_bit) || network_session_manager_has_active_party() ||
		network_session_manager_is_joining())
	{
		searching = false;
	}
	list.searching = searching;
	c_ui_widget::update_tree();
}

// Show the variant's game type icon and up to five settings, and update the last game's results label.
// Even without a variant, show the label if the last game has players and hide it otherwise.
// @retail 0x2501c0
void session_lobby_screen_update_variant_info(c_session_lobby_screen *screen, s_game_variant *variant)
{
	short indices[k_lobby_setting_count];
	long results_index;
	long i;
	// Campaign has its own results label and no variant settings.
	// Filling both bytes of each label index with 0xff gives NONE.
	switch (screen->current_pane)
	{
	case _lobby_pane_custom_game:
		for (i = 0; i < k_lobby_setting_count; ++i)
			indices[i] = (short)(i + k_first_lobby_setting_label);
		results_index = _lobby_label_last_results;
		break;
	case _lobby_pane_campaign:
		memset(indices, 0xff, sizeof(indices));
		results_index = _lobby_label_last_results_in_campaign;
		break;
	case _lobby_pane_matchmaking:
		for (i = 0; i < k_lobby_setting_count; ++i)
			indices[i] = (short)(i + k_first_lobby_setting_label);
		results_index = _lobby_label_last_results;
		break;
	default:
		memset(indices, 0xff, sizeof(indices));
		results_index = NONE;
		break;
	}
	c_ui_widget *settings[k_lobby_setting_count];
	for (i = 0; i < k_lobby_setting_count; ++i)
		settings[i] = screen->find_text(indices[i]);
	c_ui_widget *title = screen->find_child(_ui_widget_label, _lobby_label_game_type, false);
	c_label_widget_base *caption = (c_label_widget_base *)screen->find_child(_ui_widget_label, _lobby_label_variant,
		false);
	c_ui_widget *bitmap = screen->find_child(_ui_widget_image, _lobby_image_game, false);
	c_ui_widget *results_text = screen->find_text((short)results_index);
	if (variant)
	{
		s_screen_definition *definition = screen_get_definition(screen);
		if (title)
			title->is_visible = true;
		if (caption)
			caption->widget_text_set_from_screen(_text_variant_name);
		game_variant_show_type_icon(variant, bitmap);
		// All rules use the screen's separator or an empty string if it has no string list.
		if (definition)
		{
			word separator[k_ui_text_capacity];
			separator[0] = 0;
			if (definition->string_list_index != NONE)
				localized_text_copy(definition->string_list_index,
					screen_definition_get_block_value(definition, k_screen_text_block,
					_screen_text_setting_separator), separator);
			for (i = 0; i < k_lobby_setting_count; ++i)
				game_variant_setting_show_text(variant, i, settings[i], separator, screen->text[i].text);
		}
	}
	if (results_text)
		results_text->is_visible = g_postgame_player_count > 0;
}

// Fills the last pane: the game type, up to six settings and the map.
// It lists the names of the teams for a playlist in which each party forms its own team.
// @retail 0x251d84
void matchmaking_screen_update_game_info(c_matchmaking_screen *screen)
{
	struct s_local_text
	{
		word text[k_ui_text_capacity];
		word *data() { return text; }
	};
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();
	c_ui_widget *title = screen->find_child(_ui_widget_label, _matchmaking_label_title, false);
	c_ui_widget *teams = screen->find_child(_ui_widget_label, _matchmaking_label_team_names, false);
	c_ui_widget *setting0 = screen->find_child(_ui_widget_label, k_first_matchmaking_setting_label, false);
	c_ui_widget *setting1 = screen->find_child(_ui_widget_label, k_first_matchmaking_setting_label + 1, false);
	c_ui_widget *setting2 = screen->find_child(_ui_widget_label, k_first_matchmaking_setting_label + 2, false);
	c_ui_widget *setting3 = screen->find_child(_ui_widget_label, k_first_matchmaking_setting_label + 3, false);
	c_ui_widget *setting4 = screen->find_child(_ui_widget_label, k_first_matchmaking_setting_label + 4, false);
	c_ui_widget *setting5 = screen->find_child(_ui_widget_label, k_first_matchmaking_setting_label + 5, false);
	c_label_widget_base *caption = (c_label_widget_base *)screen->find_child(_ui_widget_label,
		_matchmaking_label_variant, false);
	c_ui_widget *bitmap = screen->find_child(_ui_widget_image, _matchmaking_image_game_type, false);
	if (caption)
		caption->widget_text_set_from_screen(_text_variant_name);
	if (session_hopper_party_forms_team())
	{
		s_local_text buffer;
		buffer.text[0] = 0;
		matchmaking_append_team_names(screen, buffer.text);
		teams->widget_get_text()->set_text(buffer.data());
	}
	// The sixth label must exist for the rules or the game type icon to appear.
	if (variant && setting5)
	{
		s_screen_definition *definition = screen_get_definition(screen);
		game_variant_show_type_icon(variant, bitmap);
		if (definition)
		{
			s_local_text separator;
			separator.text[0] = 0;
			if (definition->string_list_index != NONE)
				localized_text_copy(definition->string_list_index,
					screen_definition_get_block_value(definition, k_screen_text_block,
					_screen_text_setting_separator), separator.text);
			game_variant_setting_show_text(variant, 0, setting0, separator.text,
				screen->texts[0].text);
			game_variant_setting_show_text(variant, 1, setting1, separator.text,
				screen->texts[1].text);
			game_variant_setting_show_text(variant, 2, setting2, separator.text,
				screen->texts[2].text);
			game_variant_setting_show_text(variant, 3, setting3, separator.text,
				screen->texts[3].text);
			game_variant_setting_show_text(variant, 4, setting4, separator.text,
				screen->texts[4].text);
			game_variant_setting_show_text(variant, 5, setting5, separator.text,
				screen->texts[5].text);
		}
	}
	// The title appears only while the countdown runs.
	if (title)
		title->is_visible = network_session_manager_get_countdown_seconds() != NONE;
	matchmaking_screen_update_map_image(screen);
}

// Show the pane for the current stage of matchmaking and update its contents.
// Pane changes restart the leave timer. Entering the gathering or a later pane closes the online menu.
// The game pane also plays a sound. Try to open the leave prompt when offline or when no local player
// is signed in. The waiting and game panes block it for one minute, then close it on its next update.
// @retail 0x251b39
void c_matchmaking_screen::update_tree()
{
	if (!ANIMATION_FLAG(animation, _animation_closing_bit))
	{
		long pane = matchmaking_screen_get_pane();
		if (current_pane != pane)
		{
			// Pane selection reads the low word of the local copy.
			long pane_offset = pane;
			select_pane((short *)&pane_offset);
			matchmaking_stage = session_matchmaking_get_stage();
			current_pane = pane;
			pane_start_time = network_clock_now();
			if (current_pane >= _matchmaking_pane_gathering)
				window_manager_online_menu_close();
			if (pane == _matchmaking_pane_game)
				ui_play_sound(_ui_sound_match_ready);
			set_focus(true);
		}
		switch (pane)
		{
		case _matchmaking_pane_search:
			matchmaking_screen_update_title(this);
			break;
		case _matchmaking_pane_gathering:
			matchmaking_screen_update_gathering(this);
			break;
		case _matchmaking_pane_waiting:
			goto check_sign_in;
		case _matchmaking_pane_game:
			matchmaking_screen_update_game_info(this);
			break;
		}
	check_sign_in:
		if (!online_is_logged_on() || !player_slot_count_active())
		{
			// Mark the screen's stage inactive. The next pane change reads the session's stage again.
			matchmaking_stage = _matchmaking_stage_inactive;
			matchmaking_screen_ask_to_leave(this, 0);
		}
	}
	c_ui_widget::update_tree();
}
