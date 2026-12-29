// @flags /O1 /Oi /arch:SSE /Gr
/* The statistics screen that opens after a multiplayer game, and that the lobby opens again for the last
   game. It is a tab bar over six tabs, each a screen with one list: the team standings, the player scores,
   the kills and deaths, the kills between players, the medals and the accuracy.
   Start at postgame_statistics_build_rows, which copies the rows from the results when the game ends, and at
   c_postgame_statistics_screen::load, near the end, which puts the tabs together. */

#include "base_definitions.h"
#include "game_time_conversion.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "data_array.h"
#include "globals.h"
#include "slot_handler.h"
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "online_y_menu.h"
#include "postgame_statistics_storage.h"

#include "postgame_statistics.h"
#include "session_local_users.h"
#include "network_session_leader_query.h"
#include "session_lobby_hosting.h"
#include "session_lobby.h"
#include "online_tasks.h"
#include "player_slot_state.h"
#include "player_slot_online_status.h"
#include "window_manager.h"
#include "unicode_strings.h"
#include "user_interface_allocator.h"
#include "network_voice.h"
#include "settings_and_options_screens.h"
#include "menu_screens.h"
#include "network_session_screens.h"
#include "widget_item_range.h"
#include "ui_widgets.h"
#include "record_pool.h"
#include "unicode_string_format.h"
#include "game_engine_shared_rules.h"
#include "game_engine_state_queries.h"
#include "game_results_record_and_updates.h"
#include "game_results_queries.h"
#include "unicode_characters.h"
#include "game_engine_standing_text.h"
#include "game_results_recording.h"
#include "player_team_colors.h"
#include "color_conversion.h"
#include "online_y_menu_selected_player.h"
#include "interface_rectangle.h"
#include "packed_shader_alpha.h"
#include "online_player_status_texts.h"
#include "saved_game_variant_types.h"
#include "screen_ids.h"

long network_clock_now(void);
long network_clock_elapsed(long time);

// Starts the player's name, score and standing as empty strings.
// @retail 0x232d54
s_postgame_player::s_postgame_player()
{
	name[0] = 0;
	score_text[0] = 0;
	standing_text[0] = 0;
}

/* The string handles (string_handles.h) of the texts on this screen. The titles and headings of the tabs come
   first, then the names of the medals, the formats and the button prompts. */
enum
{
	_text_report_players = 0x6000734,

	_text_report_place = 0x5000733,
	_text_report_score = 0x5000735,
	_text_report_kills = 0x5000739,
	_text_report_assists = 0x7000737,
	_text_report_deaths = 0x6000738,
	_text_report_suicides = 0x800073c,
	_text_report_killed = 0xa00073a,
	_text_report_killed_by = 0xd00073b,
	_text_report_medal_count = 0xc00073f,
	_text_report_medal_names = 0xa000740,
	_text_report_shots_hit = 0x900075a,
	_text_report_shots_fired = 0xb00075b,
	_text_report_hit_percentage = 0xe00075c,
	_text_report_headshots = 0xa00075d,

	/* the two columns that depend on the game type */
	_text_report_average_life = 0x8000723,
	_text_report_longest_kill_streak = 0xa000724,
	_text_report_flag_carriers_killed = 0xa000725,
	_text_report_flags_grabbed = 0xc000726,
	_text_report_kills_of_hill_occupants = 0xd000728,
	_text_report_kills_from_the_hill = 0xf000729,
	_text_report_ball_carriers_killed = 0xd00072a,
	_text_report_kills_as_ball_carrier = 0xf00072b,
	_text_report_juggernauts_killed = 0xc00072d,
	_text_report_kills_as_juggernaut = 0xd00072e,
	_text_report_territories_taken = 0xb00072f,
	_text_report_territories_lost = 0xa000730,
	_text_report_bombs_grabbed = 0xa000731,
	_text_report_bomb_carriers_killed = 0xa000732,

	/* Rapid kills in e_game_medal order. The last medal covers seven or more kills. */
	_text_medal_chain_2 = 0xf000741,
	_text_medal_chain_3 = 0xf000742,
	_text_medal_chain_4 = 0xf000743,
	_text_medal_chain_5 = 0xf000744,
	_text_medal_chain_6 = 0xf000745,
	_text_medal_chain_7 = 0xf000746,
	/* Medals for particular kinds of kills and for boarding a vehicle. Boarding requires no kill.
	   Medal 10 has a text but is never awarded. */
	_text_medal_sniper_kill = 0xb000747,
	_text_medal_collision = 0xe000748,
	_text_medal_melee = 0x9000749,
	_text_medal_stealth = 0xc00074a,
	_text_medal_unused_10 = 0xe00074b,
	_text_medal_boarding = 0xf00074c,
	_text_medal_stuck = 0xb00074d,
	/* so many kills without a death */
	_text_medal_streak_5 = 0x1000074e,
	_text_medal_streak_10 = 0x1100074f,
	_text_medal_streak_15 = 0x11000750,
	_text_medal_streak_20 = 0x11000751,
	_text_medal_streak_25 = 0x11000752,
	/* flags and bombs; nothing gives the last */
	_text_medal_flag_grab = 0x9000753,
	_text_medal_flag_carrier_kill = 0x11000754,
	_text_medal_flag_returned = 0xb000755,
	_text_medal_bomb_planted = 0xa000756,
	_text_medal_bomb_carrier_kill = 0x11000757,
	_text_medal_unused_23 = 0xd000758,

	/* formats */
	_text_report_minutes_and_seconds = 0xb000736,
	_text_report_percentage = 0x11000759,

	/* what the buttons do (e_report_prompt) */
	_text_report_buttons_member_with_actions = 0x1d000764,
	_text_report_buttons_with_actions = 0x16000763,
	_text_report_buttons_member = 0xd000766,
	_text_report_buttons = 0x6000765
};

/* What the buttons do, for a party member other than the leader during the report and for everybody else,
   with and without prompts for online actions. */
enum e_report_prompt
{
	_report_prompt_member_with_actions,
	_report_prompt_with_actions,
	_report_prompt_member,
	_report_prompt_others,

	k_report_prompt_count
};

enum
{
	k_postgame_tab_count = 6,
	k_report_three_column_empty_label = 4,
	k_report_five_column_empty_label = 6,
	k_report_alpha_shift = 24,
	k_report_text_capacity = 0x100,
	k_named_medal_count = 0x18,
	k_shown_medal_limit = 8,

	/* The categories of damage that count for the accuracy, as game_results_category_from_damage_type numbers
	   them. Categories 0 to 4, among them falls, collisions and ordinary melee, do not count. Neither do 39
	   and 40. */
	k_first_accuracy_category = 5,
	k_accuracy_category_end = 39,

	k_unused_random_limit = 15000,

	/* When the screen opens after a game, a black overlay hides the statistics for the first time and fades
	   out during the second. Both are in milliseconds. */
	k_report_black_time = 2000,
	k_report_fade_time = 2000
};

/* 1 / k_report_fade_time */
#define k_report_fade_rate 0.0005f

/* the gray in which the name of a player who has left is written */
#define k_absent_player_gray 0.3f

/* c_postgame_statistics_list::row_kind */
enum
{
	_postgame_row_player = 0,
	_postgame_row_team
};

/* the pale tone of a team's color in which the team's row is written */
#define k_team_text_saturation 0.20833333f
#define k_team_text_brightness 0.7916667f

/* Counts the rows in use in g_postgame_players and g_postgame_teams. Outside a game, joining a player
   outside the current session sets both counts to 0. */
long g_postgame_player_count;
long g_postgame_team_count;

/* Each list makes its own entries and fills its own columns. The five player lists read the same
   stored player rows. The team standings read the stored team rows. */
class c_postgame_statistics_list : public c_ui_item_list
{
public:
	c_postgame_statistics_list(bool selection_disabled, long count, long row_kind, word user_flags);

	/* Returns the array of row widgets. The original shares this code with
	   c_legalese_acceptance_list (user_interface_list_methods.cpp). */
	virtual void *get_item_data() { return items; }
	/* Returns the number of row widgets, even when fewer results are in use.
	   The original shares this code with c_matchmaking_list (user_interface_list_methods.cpp). */
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *item, long unused);
	virtual bool focus_is_on_item(c_ui_widget *item);
	/* writes the row's statistics into the texts of the item */
	virtual void fill_row(c_ui_widget *item, long row) = 0;
	virtual void handle_item(s_widget_event_header **controller, long *datum_index);

	void show_row(long row, c_ui_widget *item);

	c_ui_list_entry items[k_postgame_row_limit];
	c_list_item_handler handler;
	bool selection_disabled;
	long count;
	/* a row of a team has no voice icon */
	long row_kind;
};

/* The name, place and score of each team. */
class c_postgame_team_standings_list : public c_postgame_statistics_list
{
public:
	c_postgame_team_standings_list(word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

/* The name, place and score of each player, and two statistics that depend on the game type. */
class c_postgame_player_scores_list : public c_postgame_statistics_list
{
public:
	c_postgame_player_scores_list(bool selection_disabled, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

/* The kills, assists, deaths and suicides of each player. */
class c_postgame_combat_totals_list : public c_postgame_statistics_list
{
public:
	c_postgame_combat_totals_list(bool selection_disabled, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

/* How often the selected player killed each player, and the reverse. */
class c_postgame_versus_list : public c_postgame_statistics_list
{
public:
	c_postgame_versus_list(bool is_lobby_review, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
	virtual void handle_item(s_widget_event_header **controller, long *datum_index);

	/* the lobby opened the screen for the last game */
	bool is_lobby_review;
};

/* The number of medals of each player and the names of up to eight kinds. */
class c_postgame_medals_list : public c_postgame_statistics_list
{
public:
	c_postgame_medals_list(bool selection_disabled, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

/* The hits, shots fired, hit percentage and headshots of each player. */
class c_postgame_accuracy_list : public c_postgame_statistics_list
{
public:
	c_postgame_accuracy_list(bool selection_disabled, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

/* Each tab passes events to the tab bar, which switches tabs and forwards other events such as B to
   the statistics screen. Tabs cannot load on their own. The original shares one copy of handle_event and one
   of get_load_proc among them.
   The labels of a tab are numbered: 0 is the title over the names, the headings of the other columns follow
   from the left, and the one after a gap (4 or 6) says that the list is empty. The labels of a row have the
   numbers of their columns. */
class c_postgame_team_standings_tab : public c_ui_screen
{
public:
	c_postgame_team_standings_tab(long screen_id, long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	c_postgame_team_standings_list list;
};

class c_postgame_player_scores_tab : public c_ui_screen
{
public:
	c_postgame_player_scores_tab(long screen_id, long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	c_postgame_player_scores_list list;
};

class c_postgame_combat_totals_tab : public c_ui_screen
{
public:
	c_postgame_combat_totals_tab(long screen_id, long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	c_postgame_combat_totals_list list;
};

class c_postgame_versus_tab : public c_ui_screen
{
public:
	c_postgame_versus_tab(long screen_id, long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	c_postgame_versus_list list;
};

class c_postgame_medals_tab : public c_ui_screen
{
public:
	c_postgame_medals_tab(long screen_id, long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	c_postgame_medals_list list;
};

class c_postgame_accuracy_tab : public c_ui_screen
{
public:
	c_postgame_accuracy_tab(long screen_id, long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	c_postgame_accuracy_list list;
};

/* The game opens _screen_match_results at its end, and the lobby _screen_match_results_of_last_game to look at the
   last game again. */
class c_postgame_statistics_screen : public c_ui_screen
{
public:
	c_postgame_statistics_screen(long screen_id, long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual bool handle_event(s_widget_event *event);
	virtual void before_load();
	virtual void load(void *parameters);
	virtual void after_render(void *window);
	virtual screen_load_proc get_load_proc();

	bool handle_back(s_widget_event *event);

	bool tab_is_current(c_ui_screen *tab)
	{
		return tab && tab == tab_bar.focused;
	}

	c_y_menu_tab_bar tab_bar;
	c_postgame_team_standings_tab team_standings_tab;
	c_postgame_player_scores_tab player_scores_tab;
	c_postgame_combat_totals_tab combat_totals_tab;
	c_postgame_versus_tab versus_tab;
	c_postgame_medals_tab medals_tab;
	c_postgame_accuracy_tab accuracy_tab;
	/* the lobby opened the screen for the last game */
	bool is_lobby_review;
	/* when the screen opened, in milliseconds */
	long start_time;
	/* below k_unused_random_limit; nothing reads it */
	long unused_random_number;
};

/* The type of the game that the statistics are for (_match_engine_*). */
long g_postgame_statistics_game_type;

/* Returns screen_load_none because the tab cannot reopen as a separate screen. */
// @retail 0x232d48
screen_load_proc c_postgame_team_standings_tab::get_load_proc()
{
	return screen_load_none;
}

/* Shows the title of the tab and the headings over its columns, as load of the other tabs does. */
// @retail 0x23381b
void c_postgame_team_standings_tab::load(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *heading1;
	c_label_widget_base *heading2;

	c_ui_widget::initialize();
	title = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
	heading1 = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	heading2 = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	if (title)
	{
		title->widget_text_set_from_screen(_player_text_teams);
		title->is_visible = true;
	}
	if (heading1)
	{
		heading1->widget_text_set_from_screen(_text_report_place);
		heading1->is_visible = true;
	}
	if (heading2)
	{
		heading2->widget_text_set_from_screen(_text_report_score);
		heading2->is_visible = true;
	}
}

/* Shows the player heading and the two directions of the kill comparison. */
// @retail 0x233b81
void c_postgame_versus_tab::load(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *heading1;
	c_label_widget_base *heading2;

	c_ui_widget::initialize();
	title = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
	heading1 = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	heading2 = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	if (title)
	{
		title->widget_text_set_from_screen(_text_report_players);
		title->is_visible = true;
	}
	if (heading1)
	{
		heading1->widget_text_set_from_screen(_text_report_killed);
		heading1->is_visible = true;
	}
	if (heading2)
	{
		heading2->widget_text_set_from_screen(_text_report_killed_by);
		heading2->is_visible = true;
	}
}

/* Labels the player, medal count and medal names on the medals tab. */
// @retail 0x233c35
void c_postgame_medals_tab::load(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *heading1;
	c_label_widget_base *heading2;

	c_ui_widget::initialize();
	title = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
	heading1 = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	heading2 = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	if (title)
	{
		title->widget_text_set_from_screen(_text_report_players);
		title->is_visible = true;
	}
	if (heading1)
	{
		heading1->widget_text_set_from_screen(_text_report_medal_count);
		heading1->is_visible = true;
	}
	if (heading2)
	{
		heading2->widget_text_set_from_screen(_text_report_medal_names);
		heading2->is_visible = true;
	}
}

/* Labels the player, kills, assists, deaths and suicides on the combat tab. */
// @retail 0x233a7e
void c_postgame_combat_totals_tab::load(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *heading1;
	c_label_widget_base *heading2;
	c_label_widget_base *heading3;
	c_label_widget_base *heading4;

	c_ui_widget::initialize();
	title = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
	heading1 = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	heading2 = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	heading3 = (c_label_widget_base *)find_child(_ui_widget_label, 3, false);
	heading4 = (c_label_widget_base *)find_child(_ui_widget_label, 4, false);
	if (title)
	{
		title->widget_text_set_from_screen(_text_report_players);
		title->is_visible = true;
	}
	if (heading1)
	{
		heading1->widget_text_set_from_screen(_text_report_kills);
		heading1->is_visible = true;
	}
	if (heading2)
	{
		heading2->widget_text_set_from_screen(_text_report_assists);
		heading2->is_visible = true;
	}
	if (heading3)
	{
		heading3->widget_text_set_from_screen(_text_report_deaths);
		heading3->is_visible = true;
	}
	if (heading4)
	{
		heading4->widget_text_set_from_screen(_text_report_suicides);
		heading4->is_visible = true;
	}
}

/* Labels the player, hits, shots, hit percentage and headshots on the accuracy tab. */
// @retail 0x233d07
void c_postgame_accuracy_tab::load(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *heading1;
	c_label_widget_base *heading2;
	c_label_widget_base *heading3;
	c_label_widget_base *heading4;

	c_ui_widget::initialize();
	title = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
	heading1 = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	heading2 = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	heading3 = (c_label_widget_base *)find_child(_ui_widget_label, 3, false);
	heading4 = (c_label_widget_base *)find_child(_ui_widget_label, 4, false);
	if (title)
	{
		title->widget_text_set_from_screen(_text_report_players);
		title->is_visible = true;
	}
	if (heading1)
	{
		heading1->widget_text_set_from_screen(_text_report_shots_hit);
		heading1->is_visible = true;
	}
	if (heading2)
	{
		heading2->widget_text_set_from_screen(_text_report_shots_fired);
		heading2->is_visible = true;
	}
	if (heading3)
	{
		heading3->widget_text_set_from_screen(_text_report_hit_percentage);
		heading3->is_visible = true;
	}
	if (heading4)
	{
		heading4->widget_text_set_from_screen(_text_report_headshots);
		heading4->is_visible = true;
	}
}

/* Labels the player, place, score and the two columns between them on the scores tab. The game type determines
   the headings of those two. */
// @retail 0x2338cf
void c_postgame_player_scores_tab::load(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *heading1;
	c_label_widget_base *heading2;
	c_label_widget_base *column1;
	c_label_widget_base *column2;

	c_ui_widget::initialize();
	title = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
	heading1 = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	heading2 = (c_label_widget_base *)find_child(_ui_widget_label, 4, false);
	column1 = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	column2 = (c_label_widget_base *)find_child(_ui_widget_label, 3, false);
	// Every game uses the same player, place and score headings.
	if (title)
	{
		title->widget_text_set_from_screen(_text_report_players);
		title->is_visible = true;
	}
	if (heading1)
	{
		heading1->widget_text_set_from_screen(_text_report_place);
		heading1->is_visible = true;
	}
	if (heading2)
	{
		heading2->widget_text_set_from_screen(_text_report_score);
		heading2->is_visible = true;
	}
	// The two middle headings change as a pair.
	if (column1 && column2)
	{
		if (g_postgame_statistics_game_type == _match_engine_slayer)
		{
			column1->widget_text_set_from_screen(_text_report_average_life);
			column2->widget_text_set_from_screen(_text_report_longest_kill_streak);
		}
		else if (g_postgame_statistics_game_type == _match_engine_capture_the_flag)
		{
			column1->widget_text_set_from_screen(_text_report_flag_carriers_killed);
			column2->widget_text_set_from_screen(_text_report_flags_grabbed);
		}
		else if (g_postgame_statistics_game_type == _match_engine_oddball)
		{
			column1->widget_text_set_from_screen(_text_report_ball_carriers_killed);
			column2->widget_text_set_from_screen(_text_report_kills_as_ball_carrier);
		}
		else if (g_postgame_statistics_game_type == _match_engine_king_of_the_hill)
		{
			column1->widget_text_set_from_screen(_text_report_kills_of_hill_occupants);
			column2->widget_text_set_from_screen(_text_report_kills_from_the_hill);
		}
		else if (g_postgame_statistics_game_type == _match_engine_juggernaut)
		{
			column1->widget_text_set_from_screen(_text_report_juggernauts_killed);
			column2->widget_text_set_from_screen(_text_report_kills_as_juggernaut);
		}
		else if (g_postgame_statistics_game_type == _match_engine_territories)
		{
			column1->widget_text_set_from_screen(_text_report_territories_taken);
			column2->widget_text_set_from_screen(_text_report_territories_lost);
		}
		else if (g_postgame_statistics_game_type == _match_engine_assault)
		{
			column1->widget_text_set_from_screen(_text_report_bombs_grabbed);
			column2->widget_text_set_from_screen(_text_report_bomb_carriers_killed);
		}
		column1->is_visible = true;
		column2->is_visible = true;
	}
}

// Starts the team's name, score and place as empty strings.
// @retail 0x232d67
s_postgame_team::s_postgame_team()
{
	name[0] = 0;
	score[0] = 0;
	place[0] = 0;
}

// Copies the final results of a multiplayer game into the rows of the statistics screen.
// Without an active game engine, the previous report stays available.
// @retail 0x232d77
void postgame_statistics_build_rows()
{
	if (game_engine_is_active())
	{
		bool teams = game_engine_is_team_game();
		memset(g_postgame_players, 0, sizeof(g_postgame_players));
		memset(g_postgame_teams, 0, sizeof(g_postgame_teams));
		long player_count, team_count;
		long players[k_postgame_row_limit], team_indices[k_postgame_row_limit];
		// Players and teams each appear in order of standing.
		game_results_list_players_and_teams(players, &player_count, &team_count, team_indices);
		g_postgame_player_count = player_count;
		g_postgame_team_count = team_count;
		g_postgame_statistics_game_type = game_results_get_game_type();
		s_event_name_buffer name;
		word team_score_or_player_standing[k_report_text_capacity];
		word team_standing_or_player_score[k_report_text_capacity];
		/* the rows of the teams */
		if (teams)
		{
			for (long i = 0; i < team_count; i++)
			{
				long team = team_indices[i];
				name.text[0] = 0;
				team_score_or_player_standing[0] = 0;
				team_standing_or_player_score[0] = 0;
				name.game_engine_event_team_name(team);
				unicode_string_copy(g_postgame_teams[i].name, name.text, k_postgame_name_length);
				game_engine_score_to_text(game_results_get_team_score(team), team_score_or_player_standing);
				unicode_string_copy(g_postgame_teams[i].score, team_score_or_player_standing, k_postgame_text_length);
				g_postgame_teams[i].standing = (short)game_results_get_team_standing(team);
				g_postgame_teams[i].color_index = (short)team;
				game_engine_get_standing_text(g_postgame_teams[i].standing, team_standing_or_player_score);
				unicode_string_copy(g_postgame_teams[i].place, team_standing_or_player_score, k_postgame_text_length);
			}
		}

		/* Both axes of the kill table follow the sorted player rows.
		   players[row] and players[column] give the original results slots of the killer and victim. */
		for (long row = 0; row < g_postgame_player_count; row++)
		{
			long player = players[row];
			team_standing_or_player_score[0] = 0;
			team_score_or_player_standing[0] = 0;
			for (long column = 0; column < g_postgame_player_count; column++)
				g_postgame_players[row].kills_against_player[column] =
					game_results_get_player_versus_statistic(player, players[column], (long)_versus_kills);
			g_postgame_players[row].medal_count = 0;
			g_postgame_players[row].medals = 0;
			/* Count every medal, but show only the highest medal earned in each of two groups,
			   kill streaks and rapid kills. */
			bool has_streak_medal = false, has_rapid_kill_medal = false;
			for (long medal = k_game_medal_count - 1; medal >= 0; medal--)
			{
				long count = game_results_get_player_medal_count(player, medal);
				if (count > 0)
				{
					if (medal <= k_last_kill_streak_medal && medal >= k_first_kill_streak_medal)
					{
						if (!has_streak_medal)
						{
							has_streak_medal = true;
							g_postgame_players[row].medals |= 1 << medal;
						}
					}
					else if (medal <= k_last_rapid_kill_medal && medal >= k_first_rapid_kill_medal)
					{
						if (!has_rapid_kill_medal)
						{
							has_rapid_kill_medal = true;
							g_postgame_players[row].medals |= 1 << medal;
						}
					}
					else
						g_postgame_players[row].medals |= 1 << medal;
					g_postgame_players[row].medal_count += count;
				}
			}
			unicode_string_copy(g_postgame_players[row].name, (word *)game_results_get_player_name(player),
				k_postgame_name_length);
			// Oddball, King of the Hill and Territories show scores as time.
			game_engine_score_to_text(game_results_get_player_score(player), team_standing_or_player_score);
			unicode_string_copy(g_postgame_players[row].score_text, team_standing_or_player_score,
				k_postgame_text_length);
			g_postgame_players[row].kills = game_results_get_statistic(player, NONE, _game_statistic_kills);
			g_postgame_players[row].times_killed = game_results_get_statistic(player, NONE, _game_statistic_deaths);
			g_postgame_players[row].assisted_kills = game_results_get_statistic(player, NONE, _game_statistic_assists);
			g_postgame_players[row].self_kills = game_results_get_statistic(player, NONE, _game_statistic_suicides);
			g_postgame_players[row].standing = (short)game_results_get_player_standing(player);
			// Outside team games, hide the team color. Only a missing team in the results calls for white.
			g_postgame_players[row].team_index = (short)(teams ? game_results_get_player_team(player) : NONE);
			g_postgame_players[row].has_no_team = game_results_get_player_team(player) == NONE;
			g_postgame_players[row].level = session_hopper_has_party_limits() ? game_results_get_player_level(player) :
				NONE;
			game_results_get_player_appearance(player, &g_postgame_players[row].appearance);
			game_engine_get_standing_text(g_postgame_players[row].standing, team_score_or_player_standing);
			unicode_string_copy(g_postgame_players[row].standing_text, team_score_or_player_standing,
				k_postgame_text_length);
			g_postgame_players[row].id = *(s_id_triplet *)game_results_get_player_identifier(player);
			/* the two statistics that depend on the game type; the average life is the time alive over one more than
			   the deaths */
			if (g_postgame_statistics_game_type == _match_engine_slayer)
			{
				long deaths_plus_one = game_results_get_statistic(player, NONE, _game_statistic_deaths) + 1;
				long divisor = deaths_plus_one > 1 ? deaths_plus_one : 1;
				g_postgame_players[row].primary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_seconds_alive) / divisor;
				g_postgame_players[row].secondary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_longest_kill_streak);
			}
			else if (g_postgame_statistics_game_type == _match_engine_capture_the_flag)
			{
				g_postgame_players[row].primary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_flag_carriers_killed);
				g_postgame_players[row].secondary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_flags_grabbed);
			}
			else if (g_postgame_statistics_game_type == _match_engine_oddball)
			{
				g_postgame_players[row].primary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_ball_carriers_killed);
				g_postgame_players[row].secondary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_kills_as_ball_carrier);
			}
			else if (g_postgame_statistics_game_type == _match_engine_king_of_the_hill)
			{
				g_postgame_players[row].primary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_kills_of_hill_occupants);
				g_postgame_players[row].secondary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_kills_from_the_hill);
			}
			else if (g_postgame_statistics_game_type == _match_engine_juggernaut)
			{
				g_postgame_players[row].primary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_juggernauts_killed);
				g_postgame_players[row].secondary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_kills_as_juggernaut);
			}
			else if (g_postgame_statistics_game_type == _match_engine_territories)
			{
				g_postgame_players[row].primary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_territories_taken);
				g_postgame_players[row].secondary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_territories_lost);
			}
			else if (g_postgame_statistics_game_type == _match_engine_assault)
			{
				g_postgame_players[row].primary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_bombs_grabbed);
				g_postgame_players[row].secondary_mode_statistic =
					game_results_get_statistic(player, NONE, _game_statistic_bomb_carriers_killed);
			}
			// The accuracy tab calculates hit percentage from the combined totals.
			g_postgame_players[row].shots_fired = 0;
			g_postgame_players[row].shots_hit = 0;
			g_postgame_players[row].headshot_kills = 0;
			long *shots_fired = &g_postgame_players[row].shots_fired;
			long *shots_hit = &g_postgame_players[row].shots_hit;
			long *headshots = &g_postgame_players[row].headshot_kills;
			/* Accuracy totals cover damage categories 5 through 38. Headshots count kills by headshot. */
			for (long category = k_first_accuracy_category; category < k_accuracy_category_end; category++)
			{
				*shots_fired +=
					game_results_get_player_category_statistic(player, _game_category_statistic_shots_fired, category);
				*shots_hit +=
					game_results_get_player_category_statistic(player, _game_category_statistic_shots_hit, category);
				*headshots +=
					game_results_get_player_category_statistic(player, _game_category_statistic_headshots, category);
			}
		}
	}
}

/* Shows the player's name, emblem, level and team color. The name is gray if the player is absent
   from the current live session. The original checks whether the player is local and ignores the result. */
// @retail 0x233f0f
void c_postgame_statistics_list::show_row(long row, c_ui_widget *item)
{
	s_widget_item definition;
	color3f gray;
	bool present;

	definition.flags = 0;
	// The three 32-bit words of the stored ID have the same layout as the online user ID (XUID).
	present = network_session_interface_has_user((XUID const *)&g_postgame_players[row].id);
	if (present)
	{
		long player_index = session_party_find_xuid((XUID const *)&g_postgame_players[row].id);

		if (player_index != NONE)
		{
			session_party_player_is_local(player_index);
		}
	}
	widget_item_set_value_range(g_postgame_players[row].level, &definition);
	memcpy(definition.appearance, &g_postgame_players[row].appearance, sizeof(definition.appearance));
	definition.flags |= k_widget_item_has_appearance_flag;
	definition.display_text = (long)g_postgame_players[row].name;
	definition.flags |= k_widget_item_has_text_flag;
	definition.team_index = g_postgame_players[row].team_index;
	definition.flags |= k_widget_item_has_team_flag;
	definition.uses_default_colors = g_postgame_players[row].has_no_team;
	definition.flags |= k_widget_item_has_default_colors_flag;
	if (!present)
	{
		gray.red = k_absent_player_gray;
		gray.green = k_absent_player_gray;
		gray.blue = k_absent_player_gray;
		definition.color = gray;
		definition.flags |= k_widget_item_has_color_flag;
	}
	widget_populate_item_groups(&definition, item, 1);
}

/* Shows the voice icon of the row's player: frame 0 for a player who speaks, 1 for one who is silent, 2 for
   one who cannot talk. It hides for a player who has left the session. */
// @retail 0x233fd5
void postgame_update_voice_icon(c_postgame_statistics_list *list, long row, c_ui_widget *item)
{
	/* Nothing uses the list. The original keeps it on the stack; taking its address does that here. */
	c_postgame_statistics_list **list_reference = &list;
	c_ui_widget *bitmap = item->find_child(_ui_widget_image, 0, false);

	if (bitmap)
	{
		long player = session_active_find_xuid((XUID const *)&g_postgame_players[row].id);

		if (player != NONE)
		{
			short frame;

			if (voice_player_can_talk(player))
			{
				frame = !voice_player_is_speaking(player);
			}
			else
			{
				frame = _voice_icon_cannot_speak;
			}
			bitmap_widget_set_frame((c_ui_image *)bitmap, frame);
			bitmap->is_visible = true;
		}
		else
		{
			player_list_item_hide_voice_icon(item);
		}
	}
}

/* Makes one entry for each row; its value is the row's index. The new pool gives out its slots in order from 0,
   so the slot of an entry is the row's index too. The methods of these lists find the row by the slot. */
// @retail 0x233dcd abstract
c_postgame_statistics_list::c_postgame_statistics_list(
	bool selection_disabled, long count, long row_kind, word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_postgame_statistics_list::handle_item),
	selection_disabled(selection_disabled),
	count(count),
	row_kind(row_kind)
{
	if (count > 0)
	{
		data = user_interface_data_new("pcr list", count, sizeof(s_list_item_record));
		if (data)
		{
			record_pool_activate(data);
			for (long i = 0; i < this->count; i++)
			{
				long index = record_pool_allocate(data);

				if (index != NONE)
				{
					((s_list_item_record *)data->data)[index & k_record_pool_index_mask].item = (short)i;
				}
			}
		}
	}
	delegate_register(&item_handlers, &handler);
}

// Calls the handle_item method of the list's own class. The compiler generates this small function
// for &c_postgame_statistics_list::handle_item so the handler calls the right method.
// @retail 0x234c5f vcall 0x5c
// @retail 0x233319 destructor c_postgame_statistics_list
// @retail 0x234509 deleting c_postgame_statistics_list

/* Tells whether the list's focus is on the item. While the selection is disabled the answer is always false. */
// @retail 0x233e97
bool c_postgame_statistics_list::focus_is_on_item(c_ui_widget *item)
{
	bool result = false;

	if (selection_disabled == result)
	{
		result = c_ui_item_list::focus_is_on_item(item);
	}
	return result;
}

/* Makes the list with a row for each team. The rows cannot be selected. */
// @retail 0x234169
c_postgame_team_standings_list::c_postgame_team_standings_list(word user_flags) :
	c_postgame_statistics_list(true, g_postgame_team_count, _postgame_row_team, user_flags)
{
}

/* Makes the list with a row for each player. The rows cannot be selected in the campaign, in an offline lobby
   and when the lobby opened the screen. The same goes for the other lists of players, except the one of kills
   between players. */
// @retail 0x2342ac
c_postgame_player_scores_list::c_postgame_player_scores_list(bool selection_disabled, word user_flags) :
	c_postgame_statistics_list(selection_disabled || session_lobby_is_campaign() || session_lobby_is_offline(),
		g_postgame_player_count, _postgame_row_player, user_flags)
{
}

// Creates one row of kills, assists, deaths and suicides per player.
// @retail 0x2344cc
c_postgame_combat_totals_list::c_postgame_combat_totals_list(bool selection_disabled, word user_flags) :
	c_postgame_statistics_list(selection_disabled || session_lobby_is_campaign() || session_lobby_is_offline(),
		g_postgame_player_count, _postgame_row_player, user_flags)
{
}

/* Makes the list of kills between players. A player can always be selected here, because the selection chooses
   whose kills the list shows. */
// @retail 0x23469d
c_postgame_versus_list::c_postgame_versus_list(bool is_lobby_review, word user_flags) :
	c_postgame_statistics_list(false, g_postgame_player_count, _postgame_row_player, user_flags),
	is_lobby_review(is_lobby_review)
{
}

// Creates a row for each player, including players with no medals.
// @retail 0x2347ef
c_postgame_medals_list::c_postgame_medals_list(bool selection_disabled, word user_flags) :
	c_postgame_statistics_list(selection_disabled || session_lobby_is_campaign() || session_lobby_is_offline(),
		g_postgame_player_count, _postgame_row_player, user_flags)
{
}

// Creates a row of shooting statistics for each player.
// @retail 0x234a5a
c_postgame_accuracy_list::c_postgame_accuracy_list(bool selection_disabled, word user_flags) :
	c_postgame_statistics_list(selection_disabled || session_lobby_is_campaign() || session_lobby_is_offline(),
		g_postgame_player_count, _postgame_row_player, user_flags)
{
}

/* Opens the online actions for the chosen player. It does nothing when the user is a guest or the console is
   not logged on, in the campaign and in an offline lobby, and for the user's own row and the row of a guest.
   datum_index points at the datum index of the chosen entry in the list's pool. */
// @retail 0x23403c
void c_postgame_statistics_list::handle_item(s_widget_event_header **controller, long *datum_index)
{
	long chosen_datum_index = *datum_index;
	long row = chosen_datum_index & k_record_pool_index_mask;

	{
		XONLINE_USER user;

		// The slot getter takes a dword pointer but writes one complete XONLINE_USER.
		player_slot_get_online_user((*controller)->controller_index, (dword *)&user);
		if (selection_disabled || chosen_datum_index == NONE || !online_is_logged_on() || session_lobby_is_campaign() ||
			session_lobby_is_offline() || player_slot_is_guest((*controller)->controller_index))
		{
			return;
		}
		if (xuid_equal((XUID const *)&g_postgame_players[row].id, &user.xuid, false))
		{
			return;
		}
	}
	if (row >= 0 && row < g_postgame_player_count &&
		!XOnlineUserGuestNumber(g_postgame_players[row].id.xuid_flags))
	{
		s_target_player_selection request;
		s_screen_parameters message;

		message.unused0c = 0;
		memset(&request, 0, sizeof(request));
		request.type = _target_player_user;
		request.id = g_postgame_players[row].id;
		unicode_string_to_ascii(g_postgame_players[row].name, request.player.gamertag, XONLINE_GAMERTAG_SIZE);
		request.player.gamertag[XONLINE_GAMERTAG_SIZE - 1] = 0;
		window_manager_set_target_player(&request, _target_player_clan_forget);
		if (request.id.xuid_high | request.id.xuid_low)
		{
			screen_parameters_initialize(&message, 0, 0, 1 << (*controller)->controller_index, _window_channel_submenu,
				k_window_channel_shared_window, (long)y_menu_select_postgame_player);
			message.load(&message);
		}
	}
}

/* Opens the online actions for the chosen player, except when the lobby opened the screen. */
// @retail 0x2346c8
void c_postgame_versus_list::handle_item(s_widget_event_header **controller, long *datum_index)
{
	if (!is_lobby_review)
	{
		c_postgame_statistics_list::handle_item(controller, datum_index);
	}
}

/* Shows the team's name, place and score. The texts take a pale gray tone of the team's color, the bitmap the
   color itself. */
// @retail 0x23418a
void c_postgame_team_standings_list::fill_row(c_ui_widget *item, long row)
{
	c_ui_widget *name = item->find_child(_ui_widget_label, 0, false);
	c_ui_widget *place = item->find_child(_ui_widget_label, 1, false);
	c_ui_widget *score = item->find_child(_ui_widget_label, 2, false);
	c_ui_widget *bitmap = item->find_child(_ui_widget_image, 0, false);
	color3f bitmap_color = team_get_color(g_postgame_teams[row].color_index);
	hsv3f hsv;

	red_green_blue_to_hue(&bitmap_color, &hsv);
	hsv.saturation = k_team_text_saturation;
	hsv.value = k_team_text_brightness;
	color3f color;

	hue_to_red_green_blue(&hsv, &color);
	if (name)
	{
		name->widget_get_text()->set_text(g_postgame_teams[row].name);
		name->color = color;
	}
	if (place)
	{
		place->widget_get_text()->set_text(g_postgame_teams[row].place);
		place->color = color;
	}
	if (score)
	{
		score->widget_get_text()->set_text(g_postgame_teams[row].score);
		score->color = color;
	}
	if (bitmap)
	{
		bitmap->color = bitmap_color;
		bitmap->is_visible = true;
	}
}

/* Writes the player's name, place, score and the two statistics that postgame_statistics_build_rows chose
   for the game type. Of those two statistics, only Slayer's average life is written as minutes and seconds.
   The equal branches for each game type are written this way to match the original's code. */
// @retail 0x2342e9
void c_postgame_player_scores_list::fill_row(c_ui_widget *item, long row)
{
	c_ui_widget *row_group = item->find_child(_ui_widget_group, 0, false);
	c_ui_widget *name = row_group->find_child(_ui_widget_label, 0, false);
	c_ui_widget *standing_label = row_group->find_child(_ui_widget_label, 1, false);
	c_ui_widget *score_label = row_group->find_child(_ui_widget_label, 4, false);
	c_ui_widget *primary_label = row_group->find_child(_ui_widget_label, 2, false);
	c_ui_widget *secondary_label = row_group->find_child(_ui_widget_label, 3, false);

	// Place and score already have their display text.
	show_row(row, item);
	if (name)
	{
		name->widget_get_text()->set_text(g_postgame_players[row].name);
	}
	if (standing_label)
	{
		standing_label->widget_get_text()->set_text(g_postgame_players[row].standing_text);
	}
	if (score_label)
	{
		score_label->widget_get_text()->set_text(g_postgame_players[row].score_text);
	}
	// Unrecognized game types show zeros in both middle columns.
	if (primary_label && secondary_label)
	{
		s_string_buffer format;
		word primary_text[k_report_text_capacity];
		word secondary_text[k_report_text_capacity];
		long primary = 0;
		long secondary = 0;

		format.text[0] = 0;
		primary_text[0] = 0;
		secondary_text[0] = 0;
		if (g_postgame_statistics_game_type == _match_engine_slayer)
		{
			primary = g_postgame_players[row].primary_mode_statistic;
			secondary = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == _match_engine_capture_the_flag)
		{
			primary = g_postgame_players[row].primary_mode_statistic;
			secondary = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == _match_engine_oddball)
		{
			primary = g_postgame_players[row].primary_mode_statistic;
			secondary = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == _match_engine_king_of_the_hill)
		{
			primary = g_postgame_players[row].primary_mode_statistic;
			secondary = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == _match_engine_juggernaut)
		{
			primary = g_postgame_players[row].primary_mode_statistic;
			secondary = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == _match_engine_territories)
		{
			primary = g_postgame_players[row].primary_mode_statistic;
			secondary = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == _match_engine_assault)
		{
			primary = g_postgame_players[row].primary_mode_statistic;
			secondary = g_postgame_players[row].secondary_mode_statistic;
		}
		// The screen supplies the clock format for average life.
		if (g_postgame_statistics_game_type == _match_engine_slayer)
		{
			format.load((c_widget *)get_screen(), _text_report_minutes_and_seconds);
			unicode_string_format(primary_text, format.text, primary / k_seconds_per_minute, primary % k_seconds_per_minute);
		}
		else
		{
			unicode_string_format(primary_text, (const word *)L"%d", primary);
		}
		unicode_string_format(secondary_text, (const word *)L"%d", secondary);
		primary_label->widget_get_text()->set_text(primary_text);
		secondary_label->widget_get_text()->set_text(secondary_text);
	}
}

/* Shows the player's kills, assists, deaths and suicides in separate columns. */
// @retail 0x234527
void c_postgame_combat_totals_list::fill_row(c_ui_widget *item, long row)
{
	word text[k_report_text_capacity];
	c_ui_widget *row_group;
	c_ui_widget *name;
	c_ui_widget *kills;
	c_ui_widget *assists;
	c_ui_widget *deaths;
	c_ui_widget *suicides;

	text[0] = 0;
	row_group = item->find_child(_ui_widget_group, 0, false);
	name = row_group->find_child(_ui_widget_label, 0, false);
	kills = row_group->find_child(_ui_widget_label, 1, false);
	assists = row_group->find_child(_ui_widget_label, 2, false);
	deaths = row_group->find_child(_ui_widget_label, 3, false);
	suicides = row_group->find_child(_ui_widget_label, 4, false);
	show_row(row, item);
	if (name)
	{
		name->widget_get_text()->set_text(g_postgame_players[row].name);
	}
	if (kills)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].kills);
		kills->widget_get_text()->set_text(text);
	}
	if (assists)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].assisted_kills);
		assists->widget_get_text()->set_text(text);
	}
	if (deaths)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].times_killed);
		deaths->widget_get_text()->set_text(text);
	}
	if (suicides)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].self_kills);
		suicides->widget_get_text()->set_text(text);
	}
}

/* Writes how often the selected player killed the row's player, and the reverse. Without a selection the
   first player counts as selected. */
// @retail 0x2346d9
void c_postgame_versus_list::fill_row(c_ui_widget *item, long row)
{
	word text[k_report_text_capacity];
	c_ui_widget *row_group;
	c_ui_widget *name;
	c_ui_widget *killed;
	c_ui_widget *killed_by;
	long selected_player_row;

	text[0] = 0;
	row_group = item->find_child(_ui_widget_group, 0, false);
	name = row_group->find_child(_ui_widget_label, 0, false);
	killed = row_group->find_child(_ui_widget_label, 1, false);
	killed_by = row_group->find_child(_ui_widget_label, 2, false);
	if (get_focused_datum() != NONE)
	{
		selected_player_row = get_focused_datum() & k_record_pool_index_mask;
	}
	else
	{
		selected_player_row = 0;
	}
	show_row(row, item);
	if (name)
	{
		name->widget_get_text()->set_text(g_postgame_players[row].name);
	}
	if (killed)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[selected_player_row].kills_against_player[row]);
		killed->widget_get_text()->set_text(text);
	}
	if (killed_by)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].kills_against_player[selected_player_row]);
		killed_by->widget_get_text()->set_text(text);
	}
}

/* Shows the player's name, the number of medals and the names of up to eight kinds, from the last kind to the
   first. Only the first 24 of the 32 kinds have a name here. Every medal in e_game_medal is among them. */
// @retail 0x23482c
void c_postgame_medals_list::fill_row(c_ui_widget *item, long row)
{
	c_ui_widget *row_group = item->find_child(_ui_widget_group, 0, false);
	c_ui_widget *name = row_group->find_child(_ui_widget_label, 0, false);
	c_ui_widget *count_text = row_group->find_child(_ui_widget_label, 1, false);
	c_ui_widget *medals_text = row_group->find_child(_ui_widget_label, 2, false);
	word text[k_report_text_capacity];

	show_row(row, item);
	if (name)
	{
		name->widget_get_text()->set_text(g_postgame_players[row].name);
	}
	// Repeat medals count toward the total.
	if (count_text)
	{
		text[0] = 0;
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].medal_count);
		count_text->widget_get_text()->set_text(text);
	}
	if (medals_text)
	{
		if (g_postgame_players[row].medals)
		{
			s_string_buffer medal_name;
			long shown;
			long i;

			medal_name.text[0] = 0;
			text[0] = 0;
			shown = 0;
			/* the names of the medals, in the order of the bits */
			long string_ids[k_named_medal_count] =
			{
				_text_medal_chain_2,
				_text_medal_chain_3,
				_text_medal_chain_4,
				_text_medal_chain_5,
				_text_medal_chain_6,
				_text_medal_chain_7,
				_text_medal_sniper_kill,
				_text_medal_collision,
				_text_medal_melee,
				_text_medal_stealth,
				_text_medal_unused_10,
				_text_medal_boarding,
				_text_medal_stuck,
				_text_medal_streak_5,
				_text_medal_streak_10,
				_text_medal_streak_15,
				_text_medal_streak_20,
				_text_medal_streak_25,
				_text_medal_flag_grab,
				_text_medal_flag_carrier_kill,
				_text_medal_flag_returned,
				_text_medal_bomb_planted,
				_text_medal_bomb_carrier_kill,
				_text_medal_unused_23
			};
			// The row lists up to eight distinct medal names.
			for (i = k_named_medal_count - 1; i >= 0 && shown < k_shown_medal_limit; i--)
			{
				if (g_postgame_players[row].medals & (1 << i))
				{
					if (shown)
					{
						unicode_string_append(text, (const word *)L" ", k_report_text_capacity);
						text[k_report_text_capacity - 1] = 0;
					}
					medal_name.load((c_widget *)get_screen(), string_ids[i]);
					unicode_string_append(text, medal_name.text, k_report_text_capacity);
					shown++;
					text[k_report_text_capacity - 1] = 0;
				}
			}
			if (shown > 0)
			{
				medals_text->widget_get_text()->set_text(text);
				medals_text->is_visible = true;
				return;
			}
		}
		medals_text->is_visible = false;
	}
}

/* Writes the name, the hits, the shots fired, the percentage of hits (0 without shots) and the headshots. */
// @retail 0x234a97
void c_postgame_accuracy_list::fill_row(c_ui_widget *item, long row)
{
	s_string_buffer text;
	word percent_text[k_report_text_capacity];

	text.text[0] = 0;
	c_ui_widget *row_group = item->find_child(_ui_widget_group, 0, false);
	c_ui_widget *name = row_group->find_child(_ui_widget_label, 0, false);
	c_ui_widget *hits = row_group->find_child(_ui_widget_label, 1, false);
	c_ui_widget *fired = row_group->find_child(_ui_widget_label, 2, false);
	c_ui_widget *percent = row_group->find_child(_ui_widget_label, 3, false);
	c_ui_widget *headshots = row_group->find_child(_ui_widget_label, 4, false);
	show_row(row, item);
	if (name)
	{
		name->widget_get_text()->set_text(g_postgame_players[row].name);
	}
	if (hits)
	{
		unicode_string_format(text.text, (const word *)L"%d", g_postgame_players[row].shots_hit);
		hits->widget_get_text()->set_text(text.text);
	}
	if (fired)
	{
		unicode_string_format(text.text, (const word *)L"%d", g_postgame_players[row].shots_fired);
		fired->widget_get_text()->set_text(text.text);
	}
	if (percent)
	{
		long percentage;

		percent_text[0] = 0;
		percentage = 0;
		if (g_postgame_players[row].shots_fired > 0)
		{
			percentage = (long)((real)g_postgame_players[row].shots_hit * 100.0f /
				(real)g_postgame_players[row].shots_fired);
		}
		text.load((c_widget *)get_screen(), _text_report_percentage);
		unicode_string_format(percent_text, text.text, percentage);
		percent->widget_get_text()->set_text(percent_text);
	}
	if (headshots)
	{
		unicode_string_format(text.text, (const word *)L"%d", g_postgame_players[row].headshot_kills);
		headshots->widget_get_text()->set_text(text.text);
	}
}

/* Creates the team standings tab and its list. Each of the other five tabs also makes its own list
   and tells it whether the lobby opened the screen. When the lobby opens the screen, the player
   rows offer no online actions. */
// @retail 0x2337e9
c_postgame_team_standings_tab::c_postgame_team_standings_tab(
	long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(user_flags)
{
}

// Creates the tab for scores and the two statistics specific to the game type.
// @retail 0x233892
c_postgame_player_scores_tab::c_postgame_player_scores_tab(
	long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(screen_id == _screen_match_results_of_last_game, user_flags)
{
}

// Creates the tab for combat totals.
// @retail 0x233a41
c_postgame_combat_totals_tab::c_postgame_combat_totals_tab(
	long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(screen_id == _screen_match_results_of_last_game, user_flags)
{
}

// Creates the tab that compares each player with the selected player.
// @retail 0x233b44
c_postgame_versus_tab::c_postgame_versus_tab(
	long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(screen_id == _screen_match_results_of_last_game, user_flags)
{
}

// Creates the tab for medal counts and names.
// @retail 0x233bf8
c_postgame_medals_tab::c_postgame_medals_tab(
	long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(screen_id == _screen_match_results_of_last_game, user_flags)
{
}

// Creates the tab for accuracy and headshots.
// @retail 0x233cac
c_postgame_accuracy_tab::c_postgame_accuracy_tab(
	long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(screen_id == _screen_match_results_of_last_game, user_flags)
{
}

// @retail 0x2332a7 destructor c_postgame_team_standings_tab
// @retail 0x233ce9 deleting c_postgame_team_standings_tab

// All six tabs pass events to the widget handler and return whether it handled them.
// @retail 0x232d43
bool c_postgame_team_standings_tab::handle_event(s_widget_event *event)
{
	return c_ui_widget::handle_event(event);
}

bool c_postgame_player_scores_tab::handle_event(s_widget_event *event)
{
	return c_ui_widget::handle_event(event);
}

bool c_postgame_combat_totals_tab::handle_event(s_widget_event *event)
{
	return c_ui_widget::handle_event(event);
}

bool c_postgame_versus_tab::handle_event(s_widget_event *event)
{
	return c_ui_widget::handle_event(event);
}

bool c_postgame_medals_tab::handle_event(s_widget_event *event)
{
	return c_ui_widget::handle_event(event);
}

bool c_postgame_accuracy_tab::handle_event(s_widget_event *event)
{
	return c_ui_widget::handle_event(event);
}

/* Fills an item of the list with its row, only while the list's tab is the one that shows. The voice icon
   hides when the lobby opened the screen. */
// @retail 0x233ea9
void c_postgame_statistics_list::bind_item_row(c_ui_widget *item, long unused)
{
	c_ui_screen *tab = (c_ui_screen *)parent;
	c_postgame_statistics_screen *screen = (c_postgame_statistics_screen *)parent->parent->parent;

	if (tab != 0 && tab == screen->tab_bar.focused)
	{
		long row = widget_as_list_row(item)->datum_index & k_record_pool_index_mask;

		if (row >= 0 && row < count)
		{
			fill_row(item, row);
			if (row_kind == _postgame_row_player)
			{
				if (screen->is_lobby_review)
				{
					player_list_item_hide_voice_icon(item);
				}
				else
				{
					postgame_update_voice_icon(this, row, item);
				}
			}
		}
	}
}

/* Gives a random number from lower up to, but not including, upper, from the seed that is not deterministic. */
__forceinline short postgame_random_range(short lower, short upper)
{
	dword *seed = &g_random_seeds->local_seed;
	*seed = *seed * k_random_multiplier + k_random_increment;
	return lower + (short)(((upper - lower) * (*seed >> k_random_result_shift)) >> k_random_result_shift);
}

// Creates the tab bar and all six tabs for a new report or a lobby review.
// @retail 0x2331a2
c_postgame_statistics_screen::c_postgame_statistics_screen(
	long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	tab_bar(user_flags),
	team_standings_tab(screen_id, channel, window_slot, user_flags),
	player_scores_tab(screen_id, channel, window_slot, user_flags),
	combat_totals_tab(screen_id, channel, window_slot, user_flags),
	versus_tab(screen_id, channel, window_slot, user_flags),
	medals_tab(screen_id, channel, window_slot, user_flags),
	accuracy_tab(screen_id, channel, window_slot, user_flags),
	is_lobby_review(false),
	start_time(0),
	unused_random_number(postgame_random_range(0, k_unused_random_limit))
{
	is_lobby_review = screen_id == _screen_match_results_of_last_game;
}

// @retail 0x2332bc destructor c_postgame_statistics_screen
// @retail 0x233289 deleting c_postgame_statistics_screen

// Creates the statistics screen that opens after a game and queues it in its window.
// Without a suitable window it returns a freed screen.
// @retail 0x23334f
c_ui_screen *__stdcall postgame_create_match_report(s_screen_parameters *parameters)
{
	c_postgame_statistics_screen *screen = new c_postgame_statistics_screen(_screen_match_results,
		parameters->channel, parameters->window_slot, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// Creates the statistics screen that the lobby opens for the last game, without voice icons and online
// actions. Without a suitable window it returns a freed screen.
// @retail 0x233395
c_ui_screen *__stdcall postgame_last_game_statistics_screen_load(s_screen_parameters *parameters)
{
	c_postgame_statistics_screen *screen = new c_postgame_statistics_screen(_screen_match_results_of_last_game,
		parameters->channel, parameters->window_slot, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// Returns the loader for the end-of-game report.
// @retail 0x232d4e
screen_load_proc c_postgame_statistics_screen::get_load_proc()
{
	/* Even a lobby review reopens as the postgame report. */
	return postgame_create_match_report;
}

/* Gives all six tabs a chance to prepare before the window gives the statistics screen focus. */
// @retail 0x2333dd
void c_postgame_statistics_screen::before_load()
{
	c_ui_screen *tab;

	tab = &team_standings_tab;
	tab->before_load();
	tab = &player_scores_tab;
	tab->before_load();
	tab = &combat_totals_tab;
	tab->before_load();
	tab = &versus_tab;
	tab->before_load();
	tab = &medals_tab;
	tab->before_load();
	tab = &accuracy_tab;
	tab->before_load();
}

/* Builds the tabs with their lists. The team standings show first, or the player scores in a game without
   teams, where the first tab is hidden. */
// @retail 0x233423
void c_postgame_statistics_screen::load(void *parameters)
{
	/* The original looks up the tag of the screen's definition and does not use it. */
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		&tab_bar,
		k_postgame_tab_count,
		{
			{ 0, 0, &team_standings_tab.list, 0 },
			{ 0, 0, &player_scores_tab.list, 0 },
			{ 0, 0, &combat_totals_tab.list, 0 },
			{ 0, 0, &versus_tab.list, 0 },
			{ 0, 0, &medals_tab.list, 0 },
			{ 0, 0, &accuracy_tab.list, 0 }
		}
	};
	c_ui_screen *tab;

	tab_bar.add_child(&team_standings_tab);
	tab_bar.add_child(&player_scores_tab);
	tab_bar.add_child(&combat_totals_tab);
	tab_bar.add_child(&versus_tab);
	tab_bar.add_child(&medals_tab);
	tab_bar.add_child(&accuracy_tab);
	build(&layout);
	c_ui_widget::initialize();
	// All six tabs get headings before any list gets focus.
	tab = &team_standings_tab;
	tab->load(0);
	tab = &player_scores_tab;
	tab->load(0);
	tab = &combat_totals_tab;
	tab->load(0);
	tab = &versus_tab;
	tab->load(0);
	tab = &medals_tab;
	tab->load(0);
	tab = &accuracy_tab;
	tab->load(0);
	// This clock times the fade from black after a game.
	start_time = network_clock_now();
	if (team_standings_tab.parent)
	{
		if (g_postgame_team_count > 0)
		{
			tab = &team_standings_tab;
			tab->focus_first_child(&team_standings_tab.list);
			tab_bar.focused = tab;
		}
		else
		{
			tab = &player_scores_tab;
			tab->focus_first_child(&player_scores_tab.list);
			tab_bar.focused = tab;
			team_standings_tab.is_visible = false;
		}
	}
	else
	{
		// The report closes if the first tab never attached.
		start_animation(_widget_animation_close);
	}
}

/* Shows what the buttons do on the tab in front (e_report_prompt), and the message for an empty list when there
   are no players. */
// @retail 0x2335b7
void c_postgame_statistics_screen::update_tree()
{
	if (tab_bar.focused)
	{
		bool can_leave = !network_session_manager_is_leader() && !is_lobby_review;
		long prompt = 0;
		c_ui_widget *empty_message = 0;
		long string_ids[k_report_prompt_count] =
		{
			_text_report_buttons_member_with_actions,
			_text_report_buttons_with_actions,
			_text_report_buttons_member,
			_text_report_buttons
		};

		/* In each pair of prompts, the first offers to leave the party and the second does not.
		   Player tabs start with the pair for online actions. Team standings always use the other pair. */
		if (tab_is_current(&team_standings_tab))
		{
			prompt = can_leave ? _report_prompt_member : _report_prompt_others;
			empty_message = team_standings_tab.find_child(_ui_widget_label, k_report_three_column_empty_label, false);
		}
		else if (tab_is_current(&player_scores_tab))
		{
			prompt = !can_leave;
			empty_message = player_scores_tab.find_child(_ui_widget_label, k_report_five_column_empty_label, false);
		}
		else if (tab_is_current(&combat_totals_tab))
		{
			prompt = !can_leave;
			empty_message = combat_totals_tab.find_child(_ui_widget_label, k_report_five_column_empty_label, false);
		}
		else if (tab_is_current(&versus_tab))
		{
			prompt = !can_leave;
			empty_message = versus_tab.find_child(_ui_widget_label, k_report_three_column_empty_label, false);
		}
		else if (tab_is_current(&medals_tab))
		{
			prompt = !can_leave;
			empty_message = medals_tab.find_child(_ui_widget_label, k_report_three_column_empty_label, false);
		}
		else if (tab_is_current(&accuracy_tab))
		{
			prompt = !can_leave;
			empty_message = accuracy_tab.find_child(_ui_widget_label, k_report_five_column_empty_label, false);
		}
		/* A lobby review can still show the prompts for online actions. */
		if (!online_is_logged_on() || session_lobby_is_campaign() || session_lobby_is_offline())
		{
			if (prompt < _report_prompt_member)
			{
				prompt += _report_prompt_member;
			}
		}
		subtitle.widget_text_set_from_screen(string_ids[prompt]);
		if (empty_message)
		{
			empty_message->is_visible = g_postgame_player_count <= 0;
		}
	}
	c_ui_widget::update_tree();
}

/* Leaves the party and the match and returns true to close the dialog.
   The dialog calls this function when the player confirms the choice. */
// @retail 0x233786
bool __stdcall postgame_on_leave_confirmed(long controller_index)
{
	session_lobby_leave_both(false);
	return true;
}

/* Handles B and Back and returns true for either button. Other buttons return false.
   In a lobby review, either button closes the screen. After a match, the party leader requests
   a return to the lobby. Other players get a choice of whether to leave the party and match. */
// @retail 0x233792
bool c_postgame_statistics_screen::handle_back(s_widget_event *event)
{
	bool result = false;
	bool is_leader = network_session_manager_is_leader();

	switch (event->param)
	{
	case _gamepad_button_b:
	case _gamepad_button_back:
		if (is_lobby_review)
		{
			start_animation(_widget_animation_close);
		}
		else if (is_leader)
		{
			session_party_return_to_lobby();
		}
		else
		{
			dialog_choice_show(_window_channel_submenu, _dialog_leave_match_results, k_window_channel_shared_window,
				1 << event->controller_index, postgame_on_leave_confirmed, 0, 0);
		}
		result = true;
		break;
	}
	return result;
}

/* Passes every event to the ordinary screen handler and returns true if that handler reports it handled.
   For button events, it calls handle_back first and ignores its result. */
// @retail 0x2336ef
bool c_postgame_statistics_screen::handle_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		handle_back(event);
	}
	return c_ui_screen::handle_event(event);
}

/* Draws a black overlay over the widgets and fades it out after k_report_black_time.
   The overlay appears only when the game opens the screen. */
// @retail 0x23370e
void c_postgame_statistics_screen::after_render(void *window)
{
	if (!is_lobby_review)
	{
		long elapsed = network_clock_elapsed(start_time);
		dword color;

		if (elapsed <= k_report_black_time)
		{
			color = k_black_color;
		}
		else
		{
			long fade = elapsed - k_report_black_time;

			if (fade < 0)
			{
				fade = 0;
			}
			else if (fade > k_report_fade_time)
			{
				fade = k_report_fade_time;
			}
			color = real_to_long((1.0f - (real)fade * k_report_fade_rate) * k_shader_alpha_scale) << k_report_alpha_shift;
		}
		((c_render_window *)window)->window_fill_background(color);
	}
}
