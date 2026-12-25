// @flags /O1 /Oi /arch:SSE /Gr
/* The statistics screen that opens after a multiplayer game, and that the lobby opens again for the last
   game. It is a tab bar over six tabs, each a screen with one list: the team standings, the player scores,
   the kills and deaths, the kills between players, the medals and the accuracy. The rows are copied from
   the results of the game when it ends. */

#include "base_definitions.h"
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

long network_clock_now(void);
long network_clock_elapsed(long time);

/* Screen, dialog and widget transition animation types used by the postgame report. */
enum
{
	_postgame_screen_match_report = 0x10,
	_postgame_screen_lobby_review = 0xb9,
	_postgame_dialog_leave_game = 0x98,
	_widget_animation_close_forward = 3
};

/* c_postgame_statistics_list::row_kind */
enum
{
	_postgame_row_player = 0,
	_postgame_row_team = 1
};

/* Capacities and limits of the postgame tables, lists and text buffers. */
enum
{
	k_postgame_list_row_count = 0x10,
	k_postgame_team_capacity = 16,
	k_postgame_tab_count = 6,
	k_postgame_name_capacity = 0x20,
	k_postgame_field_text_capacity = 0x10,
	k_postgame_text_capacity = 0x100,
	k_postgame_text_limit = 0xff,
	k_online_user_dword_count = 0x1c,
	k_gamertag_capacity = 16,
	k_gamertag_limit = 15
};

/* Statistics read from game_results_get_statistic. The table in game_results_record_and_updates.cpp names
   27 and 28 after hill times, but the hill engine counts kills from inside the hill and kills of occupants. */
enum
{
	_game_results_stat_kills = 7,
	_game_results_stat_assists = 8,
	_game_results_stat_deaths = 9,
	_game_results_stat_suicides = 11,
	_game_results_stat_most_kills_in_a_row = 12,
	_game_results_stat_seconds_alive = 13,
	_game_results_stat_ctf_flag_grabs = 15,
	_game_results_stat_ctf_flag_carrier_kills = 16,
	_game_results_stat_assault_bomb_carrier_kills = 20,
	_game_results_stat_assault_bomb_grabs = 21,
	_game_results_stat_oddball_kills_as_carrier = 25,
	_game_results_stat_oddball_carrier_kills = 26,
	_game_results_stat_king_kills_from_hill = 27,
	_game_results_stat_king_hill_occupant_kills = 28,
	_game_results_stat_juggernaut_kills = 38,
	_game_results_stat_juggernaut_kills_as_juggernaut = 39,
	_game_results_stat_territories_taken = 43,
	_game_results_stat_territories_lost = 44
};

/* Statistics read from game_results_get_player_versus_statistic and game_results_get_player_category_statistic. */
enum
{
	_game_results_versus_kills = 0,
	_game_results_category_shots_fired = 4,
	_game_results_category_shots_hit = 5,
	_game_results_category_headshots = 6,
	k_first_accuracy_damage_category = 5,
	k_accuracy_damage_category_end = 39
};

/* Medal bit ranges counted in postgame_statistics_build_rows and shown in c_postgame_medals_list::fill_row. */
enum
{
	_medal_first_rapid_kill = 0,
	_medal_last_rapid_kill = 5,
	_medal_first_kill_streak = 13,
	_medal_last_kill_streak = 17,
	k_last_medal_index = 31,
	k_displayed_medal_kind_count = 0x18,
	k_last_displayed_medal_index = 0x17,
	k_maximum_displayed_medals = 8
};

/* Voice icon frame, empty-list label indices and subtitle table indices. */
enum
{
	_postgame_voice_frame_cannot_talk = 2,
	_postgame_empty_label_three_column = 4,
	_postgame_empty_label_five_column = 6,
	k_postgame_subtitle_count = 4,
	_postgame_subtitle_other_can_leave = 2,
	_postgame_subtitle_other_default = 3
};

/* String handles looked up from the postgame screen's string list. */
enum
{
	_postgame_text_place = 0x5000733,
	_postgame_text_player = 0x6000734,
	_postgame_text_score = 0x5000735,
	_postgame_text_kills = 0x5000739,
	_postgame_text_assists = 0x7000737,
	_postgame_text_deaths = 0x6000738,
	_postgame_text_suicides = 0x800073c,
	_postgame_text_killed = 0xa00073a,
	_postgame_text_killed_by = 0xd00073b,
	_postgame_text_medal_count = 0xc00073f,
	_postgame_text_medals = 0xa000740,
	_postgame_text_hits = 0x900075a,
	_postgame_text_shots = 0xb00075b,
	_postgame_text_accuracy = 0xe00075c,
	_postgame_text_headshots = 0xa00075d,

	_postgame_text_slayer_average_life = 0x8000723,
	_postgame_text_slayer_longest_streak = 0xa000724,
	_postgame_text_ctf_carrier_kills = 0xa000725,
	_postgame_text_ctf_flag_grabs = 0xc000726,
	_postgame_text_oddball_carrier_kills = 0xd00072a,
	_postgame_text_oddball_kills_as_carrier = 0xf00072b,
	_postgame_text_king_hill_occupant_kills = 0xd000728,
	_postgame_text_king_kills_from_hill = 0xf000729,
	_postgame_text_juggernaut_kills = 0xc00072d,
	_postgame_text_juggernaut_kills_as_juggernaut = 0xd00072e,
	_postgame_text_territories_taken = 0xb00072f,
	_postgame_text_territories_lost = 0xa000730,
	_postgame_text_assault_bomb_grabs = 0xa000731,
	_postgame_text_assault_carrier_kills = 0xa000732,

	_postgame_text_average_life_format = 0xb000736,
	_postgame_text_accuracy_format = 0x11000759,

	_postgame_text_subtitle_online_player_can_leave = 0x1d000764,
	_postgame_text_subtitle_online_player_default = 0x16000763,
	_postgame_text_subtitle_other_can_leave = 0xd000766,
	_postgame_text_subtitle_other_default = 0x6000765,

	/* Medal names in the bit order of s_postgame_player::medals (bits 0 through 23). */
	_postgame_medal_text_multiple_kill_2 = 0xf000741,
	_postgame_medal_text_multiple_kill_3 = 0xf000742,
	_postgame_medal_text_multiple_kill_4 = 0xf000743,
	_postgame_medal_text_multiple_kill_5 = 0xf000744,
	_postgame_medal_text_multiple_kill_6 = 0xf000745,
	_postgame_medal_text_multiple_kill_7_or_more = 0xf000746,
	_postgame_medal_text_sniper_kill = 0xb000747,
	_postgame_medal_text_collision_kill = 0xe000748,
	_postgame_medal_text_bash_kill = 0x9000749,
	_postgame_medal_text_stealth_kill = 0xc00074a,
	_postgame_medal_text_killed_vehicle = 0xe00074b,
	_postgame_medal_text_boarded_vehicle = 0xf00074c,
	_postgame_medal_text_grenade_stick = 0xb00074d,
	_postgame_medal_text_5_kills_in_a_row = 0x1000074e,
	_postgame_medal_text_10_kills_in_a_row = 0x1100074f,
	_postgame_medal_text_15_kills_in_a_row = 0x11000750,
	_postgame_medal_text_20_kills_in_a_row = 0x11000751,
	_postgame_medal_text_25_kills_in_a_row = 0x11000752,
	_postgame_medal_text_ctf_flag_grab = 0x9000753,
	_postgame_medal_text_ctf_flag_carrier_kill = 0x11000754,
	_postgame_medal_text_ctf_flag_returned = 0xb000755,
	_postgame_medal_text_ctf_bomb_planted = 0xa000756,
	_postgame_medal_text_ctf_bomb_carrier_kill = 0x11000757,
	_postgame_medal_text_ctf_bomb_defused = 0xd000758
};

/* Additional s_widget_item::flags bits not yet named in screen_widgets.h. */
#define k_widget_item_has_team_index_flag 4
#define k_widget_item_has_default_colors_flag 0x80
#define k_widget_item_has_color_flag 0x200

/* Masks, color tones, time conversions, random generator constants and overlay fade timings. */
#define k_datum_index_mask 0xffff
#define k_xuid_guest_mask 3
#define k_absent_player_color_channel 0.3f
#define k_team_text_saturation 0.20833333f
#define k_team_text_value 0.79166669f
#define k_seconds_per_minute 60
#define k_percent_scale 100.0f
#define k_random_multiplier 0x19660d
#define k_random_increment 0x3c6ef35f
#define k_random_shift 16
#define k_subtitle_pair_size 2
#define k_postgame_fade_delay_ms 2000
#define k_postgame_fade_duration_ms 2000
#define k_postgame_fade_rate 0.0005f
#define k_color_opaque_black 0xff000000
#define k_color_alpha_scale 255.0f
#define k_color_alpha_shift 24

struct s_player_ref
{
	byte unknown00[4];
	long player;
};

// @retail 0x232d54
s_postgame_player::s_postgame_player()
{
	name[0] = 0;
	score_text[0] = 0;
	standing_text[0] = 0;
}

/* The rows in use of g_postgame_players and of g_postgame_teams. Joining a player outside the session sets
   both to 0. */
long g_postgame_player_count;
long g_postgame_team_count;

/* The six lists share one entry per player or team. Each list fills its own columns. */
class c_postgame_statistics_list : public c_ui_item_list
{
public:
	c_postgame_statistics_list(bool disable_selection, long count, long kind, word user_flags);

	/* the original shares the code of c_legalese_acceptance_list here (user_interface_list_methods.cpp) */
	virtual void *get_item_data() { return items; }
	/* the original shares the code of c_matchmaking_list here (user_interface_list_methods.cpp) */
	virtual long get_item_count() { return k_postgame_list_row_count; }
	virtual void bind_item_row(c_ui_widget *item, long unused);
	virtual bool focus_is_on_item(c_ui_widget *item);
	/* writes the row's statistics into the texts of the item */
	virtual void fill_row(c_ui_widget *item, long row) = 0;
	virtual void handle_item(s_controller_reference **controller, long *item);

	void show_row(long row, c_ui_widget *item);

	c_ui_list_entry items[k_postgame_list_row_count];
	c_list_item_handler handler;
	bool selection_disabled;
	long count;
	/* _postgame_row_player or _postgame_row_team; team rows have no voice icon */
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
	c_postgame_player_scores_list(bool is_lobby_review, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

/* The kills, assists, deaths and suicides of each player. */
class c_postgame_combat_totals_list : public c_postgame_statistics_list
{
public:
	c_postgame_combat_totals_list(bool is_lobby_review, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

/* How often the selected player killed each player, and the reverse. */
class c_postgame_versus_list : public c_postgame_statistics_list
{
public:
	c_postgame_versus_list(bool is_lobby_review, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
	virtual void handle_item(s_controller_reference **controller, long *item);

	/* set when the lobby opened the screen for the last game */
	bool is_lobby_review;
};

/* The number of medals of each player and the names of up to eight kinds. */
class c_postgame_medals_list : public c_postgame_statistics_list
{
public:
	c_postgame_medals_list(bool is_lobby_review, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

/* The hits, shots fired, hit percentage and headshots of each player. */
class c_postgame_accuracy_list : public c_postgame_statistics_list
{
public:
	c_postgame_accuracy_list(bool is_lobby_review, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

/* Each tab passes events to the tab bar, which switches tabs and forwards other events such as B to
   the statistics screen. Tabs cannot load on their own. The original shares one copy of handle_event and one
   of get_load_proc among them. */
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

/* Shows the results after a game, or lets the lobby review the last game. */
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
	c_postgame_team_standings_tab tab1;
	c_postgame_player_scores_tab tab2;
	c_postgame_combat_totals_tab tab3;
	c_postgame_versus_tab tab4;
	c_postgame_medals_tab tab5;
	c_postgame_accuracy_tab tab6;
	/* set when the lobby opened the screen for the last game */
	bool is_lobby_review;
	/* when the screen opened, in milliseconds */
	long start_time;
	/* a random number from 0 to 14999 that nothing reads */
	long value5ef8;
};

/* The e_match_engine of the game the statistics are for. */
long g_postgame_statistics_game_type;

/* The create function of a tab makes no screen. */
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
	c_label_widget_base *place_heading;
	c_label_widget_base *score_heading;

	c_ui_widget::initialize();
	title = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
	place_heading = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	score_heading = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	if (title)
	{
		/* _player_text_teams in online_player_status_texts.h */
		title->widget_text_set_from_screen(0x4000278);
		title->is_visible = true;
	}
	if (place_heading)
	{
		place_heading->widget_text_set_from_screen(_postgame_text_place);
		place_heading->is_visible = true;
	}
	if (score_heading)
	{
		score_heading->widget_text_set_from_screen(_postgame_text_score);
		score_heading->is_visible = true;
	}
}

/* Shows the player heading and the two directions of the kill comparison. */
// @retail 0x233b81
void c_postgame_versus_tab::load(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *killed_heading;
	c_label_widget_base *killed_by_heading;

	c_ui_widget::initialize();
	title = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
	killed_heading = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	killed_by_heading = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	if (title)
	{
		title->widget_text_set_from_screen(_postgame_text_player);
		title->is_visible = true;
	}
	if (killed_heading)
	{
		killed_heading->widget_text_set_from_screen(_postgame_text_killed);
		killed_heading->is_visible = true;
	}
	if (killed_by_heading)
	{
		killed_by_heading->widget_text_set_from_screen(_postgame_text_killed_by);
		killed_by_heading->is_visible = true;
	}
}

/* Labels the player, medal count and medal names on the medals tab. */
// @retail 0x233c35
void c_postgame_medals_tab::load(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *count_heading;
	c_label_widget_base *medals_heading;

	c_ui_widget::initialize();
	title = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
	count_heading = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	medals_heading = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	if (title)
	{
		title->widget_text_set_from_screen(_postgame_text_player);
		title->is_visible = true;
	}
	if (count_heading)
	{
		count_heading->widget_text_set_from_screen(_postgame_text_medal_count);
		count_heading->is_visible = true;
	}
	if (medals_heading)
	{
		medals_heading->widget_text_set_from_screen(_postgame_text_medals);
		medals_heading->is_visible = true;
	}
}

/* Labels the player, kills, assists, deaths and suicides on the combat tab. */
// @retail 0x233a7e
void c_postgame_combat_totals_tab::load(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *kills_heading;
	c_label_widget_base *assists_heading;
	c_label_widget_base *deaths_heading;
	c_label_widget_base *suicides_heading;

	c_ui_widget::initialize();
	title = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
	kills_heading = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	assists_heading = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	deaths_heading = (c_label_widget_base *)find_child(_ui_widget_label, 3, false);
	suicides_heading = (c_label_widget_base *)find_child(_ui_widget_label, 4, false);
	if (title)
	{
		title->widget_text_set_from_screen(_postgame_text_player);
		title->is_visible = true;
	}
	if (kills_heading)
	{
		kills_heading->widget_text_set_from_screen(_postgame_text_kills);
		kills_heading->is_visible = true;
	}
	if (assists_heading)
	{
		assists_heading->widget_text_set_from_screen(_postgame_text_assists);
		assists_heading->is_visible = true;
	}
	if (deaths_heading)
	{
		deaths_heading->widget_text_set_from_screen(_postgame_text_deaths);
		deaths_heading->is_visible = true;
	}
	if (suicides_heading)
	{
		suicides_heading->widget_text_set_from_screen(_postgame_text_suicides);
		suicides_heading->is_visible = true;
	}
}

/* Labels the player, hits, shots, hit percentage and headshots on the accuracy tab. */
// @retail 0x233d07
void c_postgame_accuracy_tab::load(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *hits_heading;
	c_label_widget_base *shots_heading;
	c_label_widget_base *accuracy_heading;
	c_label_widget_base *headshots_heading;

	c_ui_widget::initialize();
	title = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
	hits_heading = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	shots_heading = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	accuracy_heading = (c_label_widget_base *)find_child(_ui_widget_label, 3, false);
	headshots_heading = (c_label_widget_base *)find_child(_ui_widget_label, 4, false);
	if (title)
	{
		title->widget_text_set_from_screen(_postgame_text_player);
		title->is_visible = true;
	}
	if (hits_heading)
	{
		hits_heading->widget_text_set_from_screen(_postgame_text_hits);
		hits_heading->is_visible = true;
	}
	if (shots_heading)
	{
		shots_heading->widget_text_set_from_screen(_postgame_text_shots);
		shots_heading->is_visible = true;
	}
	if (accuracy_heading)
	{
		accuracy_heading->widget_text_set_from_screen(_postgame_text_accuracy);
		accuracy_heading->is_visible = true;
	}
	if (headshots_heading)
	{
		headshots_heading->widget_text_set_from_screen(_postgame_text_headshots);
		headshots_heading->is_visible = true;
	}
}

/* The game type determines the headings for the two extra columns between place and score. */
// @retail 0x2338cf
void c_postgame_player_scores_tab::load(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *place_heading;
	c_label_widget_base *score_heading;
	c_label_widget_base *primary_heading;
	c_label_widget_base *secondary_heading;

	c_ui_widget::initialize();
	title = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
	place_heading = (c_label_widget_base *)find_child(_ui_widget_label, 1, false);
	score_heading = (c_label_widget_base *)find_child(_ui_widget_label, 4, false);
	primary_heading = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	secondary_heading = (c_label_widget_base *)find_child(_ui_widget_label, 3, false);
	if (title)
	{
		title->widget_text_set_from_screen(_postgame_text_player);
		title->is_visible = true;
	}
	if (place_heading)
	{
		place_heading->widget_text_set_from_screen(_postgame_text_place);
		place_heading->is_visible = true;
	}
	if (score_heading)
	{
		score_heading->widget_text_set_from_screen(_postgame_text_score);
		score_heading->is_visible = true;
	}
	if (primary_heading && secondary_heading)
	{
		if (g_postgame_statistics_game_type == _match_engine_slayer)
		{
			primary_heading->widget_text_set_from_screen(_postgame_text_slayer_average_life);
			secondary_heading->widget_text_set_from_screen(_postgame_text_slayer_longest_streak);
		}
		else if (g_postgame_statistics_game_type == _match_engine_capture_the_flag)
		{
			primary_heading->widget_text_set_from_screen(_postgame_text_ctf_carrier_kills);
			secondary_heading->widget_text_set_from_screen(_postgame_text_ctf_flag_grabs);
		}
		else if (g_postgame_statistics_game_type == _match_engine_oddball)
		{
			primary_heading->widget_text_set_from_screen(_postgame_text_oddball_carrier_kills);
			secondary_heading->widget_text_set_from_screen(_postgame_text_oddball_kills_as_carrier);
		}
		else if (g_postgame_statistics_game_type == _match_engine_king_of_the_hill)
		{
			primary_heading->widget_text_set_from_screen(_postgame_text_king_hill_occupant_kills);
			secondary_heading->widget_text_set_from_screen(_postgame_text_king_kills_from_hill);
		}
		else if (g_postgame_statistics_game_type == _match_engine_juggernaut)
		{
			primary_heading->widget_text_set_from_screen(_postgame_text_juggernaut_kills);
			secondary_heading->widget_text_set_from_screen(_postgame_text_juggernaut_kills_as_juggernaut);
		}
		else if (g_postgame_statistics_game_type == _match_engine_territories)
		{
			primary_heading->widget_text_set_from_screen(_postgame_text_territories_taken);
			secondary_heading->widget_text_set_from_screen(_postgame_text_territories_lost);
		}
		else if (g_postgame_statistics_game_type == _match_engine_assault)
		{
			primary_heading->widget_text_set_from_screen(_postgame_text_assault_bomb_grabs);
			secondary_heading->widget_text_set_from_screen(_postgame_text_assault_carrier_kills);
		}
		primary_heading->is_visible = true;
		secondary_heading->is_visible = true;
	}
}

// @retail 0x232d67
s_postgame_team::s_postgame_team()
{
	name[0] = 0;
	score[0] = 0;
	place[0] = 0;
}

struct s_event_name_buffer
{
	word text[k_engine_text_capacity];
	void game_engine_event_player_name(long player_index);
	void game_engine_event_team_name(long team);
};

// Copies the final results of a multiplayer game into the rows of the statistics screen.
// @retail 0x232d77
void postgame_statistics_build_rows()
{
	if (game_engine_is_active())
	{
		bool teams = game_engine_is_team_game();
		memset(g_postgame_players, 0, sizeof(g_postgame_players));
		memset(g_postgame_teams, 0, sizeof(g_postgame_teams));
		long player_count;
		long team_count;
		long players[k_variant_player_limit];
		long team_indices[k_postgame_team_capacity];
		game_results_list_players_and_teams(players, &player_count, &team_count, team_indices);
		g_postgame_player_count = player_count;
		g_postgame_team_count = team_count;
		g_postgame_statistics_game_type = game_results_get_game_type();
		s_event_name_buffer name;
		word team_score_or_player_standing[k_engine_text_capacity];
		word team_standing_or_player_score[k_engine_text_capacity];
		if (teams)
		{
			for (long i = 0; i < team_count; i++)
			{
				long team = team_indices[i];
				name.text[0] = 0;
				team_score_or_player_standing[0] = 0;
				team_standing_or_player_score[0] = 0;
				name.game_engine_event_team_name(team);
				unicode_string_copy(g_postgame_teams[i].name, name.text, k_postgame_name_capacity);
				game_engine_score_to_text(game_results_get_team_score(team), team_score_or_player_standing);
				unicode_string_copy(g_postgame_teams[i].score, team_score_or_player_standing, k_postgame_field_text_capacity);
				g_postgame_teams[i].standing = (short)game_results_get_team_standing(team);
				g_postgame_teams[i].color_index = (short)team;
				game_engine_get_standing_text(g_postgame_teams[i].standing, team_standing_or_player_score);
				unicode_string_copy(g_postgame_teams[i].place, team_standing_or_player_score, k_postgame_field_text_capacity);
			}
		}
		for (long row = 0; row < g_postgame_player_count; row++)
		{
			long player = players[row];
			team_standing_or_player_score[0] = 0;
			team_score_or_player_standing[0] = 0;
			for (long column = 0; column < g_postgame_player_count; column++)
			{
				g_postgame_players[row].kills_against_player[column] = game_results_get_player_versus_statistic(player, players[column], _game_results_versus_kills);
			}

			/* Count every medal, but mark only the highest earned kill streak and rapid kill medal for display. */
			g_postgame_players[row].medal_count = 0;
			g_postgame_players[row].medals = 0;
			bool has_kill_streak_medal = false;
			bool has_rapid_kill_medal = false;
			for (long medal = k_last_medal_index; medal >= 0; medal--)
			{
				long count = game_results_get_player_medal_count(player, medal);
				if (count > 0)
				{
					if (medal <= _medal_last_kill_streak && medal >= _medal_first_kill_streak)
					{
						if (!has_kill_streak_medal)
						{
							has_kill_streak_medal = true;
							g_postgame_players[row].medals |= 1 << medal;
						}
					}
					else if (medal <= _medal_last_rapid_kill && medal >= _medal_first_rapid_kill)
					{
						if (!has_rapid_kill_medal)
						{
							has_rapid_kill_medal = true;
							g_postgame_players[row].medals |= 1 << medal;
						}
					}
					else
					{
						g_postgame_players[row].medals |= 1 << medal;
					}
					g_postgame_players[row].medal_count += count;
				}
			}
			unicode_string_copy(g_postgame_players[row].name, (word *)game_results_get_player_name(player), k_postgame_name_capacity);
			game_engine_score_to_text(game_results_get_player_score(player), team_standing_or_player_score);
			unicode_string_copy(g_postgame_players[row].score_text, team_standing_or_player_score, k_postgame_field_text_capacity);
			g_postgame_players[row].kills = game_results_get_statistic(player, NONE, _game_results_stat_kills);
			g_postgame_players[row].times_killed = game_results_get_statistic(player, NONE, _game_results_stat_deaths);
			g_postgame_players[row].assisted_kills = game_results_get_statistic(player, NONE, _game_results_stat_assists);
			g_postgame_players[row].self_kills = game_results_get_statistic(player, NONE, _game_results_stat_suicides);
			g_postgame_players[row].standing = (short)game_results_get_player_standing(player);
			g_postgame_players[row].team_index = (short)(teams ? game_results_get_player_team(player) : NONE);
			g_postgame_players[row].has_no_team = game_results_get_player_team(player) == NONE;
			g_postgame_players[row].level = session_hopper_has_party_limits() ? game_results_get_player_level(player) : NONE;
			game_results_get_player_appearance(player, (s_game_results_appearance *)g_postgame_players[row].appearance);
			game_engine_get_standing_text(g_postgame_players[row].standing, team_score_or_player_standing);
			unicode_string_copy(g_postgame_players[row].standing_text, team_score_or_player_standing, k_postgame_field_text_capacity);
			g_postgame_players[row].id = *(s_id_triplet *)game_results_get_player_identifier(player);

			/* Slayer shows seconds alive divided by (deaths + 1), then the longest kill streak.
			   Capture the flag shows carriers killed and flags grabbed. Oddball shows carriers killed
			   and kills while carrying the ball. King of the hill shows kills of occupants and kills
			   from inside the hill. Juggernaut shows juggernauts killed and kills as juggernaut.
			   Territories shows territories taken and lost. Assault shows bombs grabbed and carriers killed. */
			if (g_postgame_statistics_game_type == _match_engine_slayer)
			{
				long deaths = game_results_get_statistic(player, NONE, _game_results_stat_deaths) + 1;
				long divisor = deaths > 1 ? deaths : 1;
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_seconds_alive) / divisor;
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_most_kills_in_a_row);
			}
			else if (g_postgame_statistics_game_type == _match_engine_capture_the_flag)
			{
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_ctf_flag_carrier_kills);
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_ctf_flag_grabs);
			}
			else if (g_postgame_statistics_game_type == _match_engine_oddball)
			{
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_oddball_carrier_kills);
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_oddball_kills_as_carrier);
			}
			else if (g_postgame_statistics_game_type == _match_engine_king_of_the_hill)
			{
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_king_hill_occupant_kills);
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_king_kills_from_hill);
			}
			else if (g_postgame_statistics_game_type == _match_engine_juggernaut)
			{
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_juggernaut_kills);
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_juggernaut_kills_as_juggernaut);
			}
			else if (g_postgame_statistics_game_type == _match_engine_territories)
			{
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_territories_taken);
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_territories_lost);
			}
			else if (g_postgame_statistics_game_type == _match_engine_assault)
			{
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_assault_bomb_grabs);
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, _game_results_stat_assault_bomb_carrier_kills);
			}

			/* Sum shots fired, hits and headshots across damage categories 5 through 38. */
			g_postgame_players[row].shots_fired = 0;
			g_postgame_players[row].shots_hit = 0;
			g_postgame_players[row].head_hits = 0;
			long *shots_fired = &g_postgame_players[row].shots_fired;
			long *shots_hit = &g_postgame_players[row].shots_hit;
			long *headshots = &g_postgame_players[row].head_hits;
			for (long category = k_first_accuracy_damage_category; category < k_accuracy_damage_category_end; category++)
			{
				*shots_fired += game_results_get_player_category_statistic(player, _game_results_category_shots_fired, category);
				*shots_hit += game_results_get_player_category_statistic(player, _game_results_category_shots_hit, category);
				*headshots += game_results_get_player_category_statistic(player, _game_results_category_headshots, category);
			}
		}
	}
}

/* Shows the player's name, emblem, level and team color. The row is gray if the player is absent
   from the current live session. The original checks whether the player is local and ignores the result. */
// @retail 0x233f0f
void c_postgame_statistics_list::show_row(long row, c_ui_widget *item)
{
	s_widget_item definition;
	color3f grey;
	bool present;

	definition.flags = 0;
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
	memcpy(definition.appearance, g_postgame_players[row].appearance, sizeof(definition.appearance));
	definition.flags |= k_widget_item_has_appearance_flag;
	definition.display_text = (long)g_postgame_players[row].name;
	definition.flags |= k_widget_item_has_text_flag;
	definition.team_index = g_postgame_players[row].team_index;
	definition.flags |= k_widget_item_has_team_index_flag;
	definition.uses_default_colors = g_postgame_players[row].has_no_team;
	definition.flags |= k_widget_item_has_default_colors_flag;
	if (!present)
	{
		grey.red = k_absent_player_color_channel;
		grey.green = k_absent_player_color_channel;
		grey.blue = k_absent_player_color_channel;
		definition.color = grey;
		definition.flags |= k_widget_item_has_color_flag;
	}
	widget_populate_item_groups(&definition, item, 1);
}

/* Shows the voice icon of the row's player: frame 0 for a player who speaks, 1 for one who is silent, 2 for
   one who cannot talk. It hides for a player who has left the session. */
// @retail 0x233fd5
void postgame_update_voice_icon(c_postgame_statistics_list *list, long row, c_ui_widget *item)
{
	/* The list is not used. Written this way to match the original's code. */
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
				frame = _postgame_voice_frame_cannot_talk;
			}
			bitmap_widget_set_frame((s_picture_widget_view *)bitmap, frame);
			bitmap->is_visible = true;
		}
		else
		{
			player_list_item_hide_voice_icon(item);
		}
	}
}

/* Makes one entry for each row; its value is the row's index. */
// @retail 0x233dcd abstract
c_postgame_statistics_list::c_postgame_statistics_list(bool disable_selection, long count, long kind, word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_postgame_statistics_list::handle_item),
	selection_disabled(disable_selection),
	count(count),
	row_kind(kind)
{
	if (count > 0)
	{
		data = user_interface_data_new("pcr list", count, sizeof(s_list_item_datum));
		if (data)
		{
			record_pool_activate(data);
			for (long i = 0; i < this->count; i++)
			{
				long datum_index = record_pool_allocate(data);

				if (datum_index != NONE)
				{
					((s_list_item_datum *)data->data)[datum_index & k_datum_index_mask].item = (short)i;
				}
			}
		}
	}
	delegate_register(&item_handlers, &handler);
}

// The compiler makes this small function for &c_postgame_statistics_list::handle_item, so that the handler
// calls the method of the list's own class.
// @retail 0x234c5f vcall 0x5c
// @retail 0x233319 destructor c_postgame_statistics_list
// @retail 0x234509 deleting c_postgame_statistics_list

/* No item counts as focused while the selection is disabled. */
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

/* Team rows cannot be selected and have no voice icon. */
// @retail 0x234169
c_postgame_team_standings_list::c_postgame_team_standings_list(word user_flags) :
	c_postgame_statistics_list(true, g_postgame_team_count, _postgame_row_team, user_flags)
{
}

/* The players cannot be selected in the campaign, in an offline lobby and when the lobby opened the screen.
   The same goes for the other lists of players, except the one of kills between players. */
// @retail 0x2342ac
c_postgame_player_scores_list::c_postgame_player_scores_list(bool is_lobby_review, word user_flags) :
	c_postgame_statistics_list(is_lobby_review || session_lobby_is_campaign() || session_lobby_is_offline(), g_postgame_player_count, _postgame_row_player, user_flags)
{
}

// @retail 0x2344cc
c_postgame_combat_totals_list::c_postgame_combat_totals_list(bool is_lobby_review, word user_flags) :
	c_postgame_statistics_list(is_lobby_review || session_lobby_is_campaign() || session_lobby_is_offline(), g_postgame_player_count, _postgame_row_player, user_flags)
{
}

/* A player can always be selected here, because the selection chooses whose kills the list shows. */
// @retail 0x23469d
c_postgame_versus_list::c_postgame_versus_list(bool is_lobby_review, word user_flags) :
	c_postgame_statistics_list(false, g_postgame_player_count, _postgame_row_player, user_flags),
	is_lobby_review(is_lobby_review)
{
}

// @retail 0x2347ef
c_postgame_medals_list::c_postgame_medals_list(bool is_lobby_review, word user_flags) :
	c_postgame_statistics_list(is_lobby_review || session_lobby_is_campaign() || session_lobby_is_offline(), g_postgame_player_count, _postgame_row_player, user_flags)
{
}

// @retail 0x234a5a
c_postgame_accuracy_list::c_postgame_accuracy_list(bool is_lobby_review, word user_flags) :
	c_postgame_statistics_list(is_lobby_review || session_lobby_is_campaign() || session_lobby_is_offline(), g_postgame_player_count, _postgame_row_player, user_flags)
{
}

/* Opens the online actions for the chosen player. It does nothing when the user is a guest or is not logged
   on, in the campaign and in an offline lobby, and for the user's own row and the row of a guest. */
// @retail 0x23403c
void c_postgame_statistics_list::handle_item(s_controller_reference **controller, long *item)
{
	long handle = *item;
	long row = handle & k_datum_index_mask;

	{
		dword local_user[k_online_user_dword_count];

		player_slot_get_online_user((*controller)->controller_index, local_user);
		if (selection_disabled || handle == NONE || !online_is_logged_on() || session_lobby_is_campaign() || session_lobby_is_offline() || player_slot_is_guest((*controller)->controller_index))
		{
			return;
		}
		if (xuid_equal((XUID const *)&g_postgame_players[row].id, (XUID const *)local_user, false))
		{
			return;
		}
	}
	if (row >= 0 && row < g_postgame_player_count && !(g_postgame_players[row].id.c & k_xuid_guest_mask))
	{
		s_target_player_selection request;
		s_screen_parameters parameters;

		parameters.field_c = 0;
		memset(&request, 0, sizeof(request));
		request.type = _target_player_user;
		request.id = g_postgame_players[row].id;
		unicode_string_to_ascii(g_postgame_players[row].name, request.player.gamertag, k_gamertag_capacity);
		request.player.gamertag[k_gamertag_limit] = 0;
		window_manager_set_target_player(&request, _target_player_clan_forget);
		if (request.id.b | request.id.a)
		{
			screen_parameters_initialize(&parameters, 0, 0, 1 << (*controller)->controller_index, _window_channel_3, k_window_channel_shared_window, (long)y_menu_select_postgame_player);
			parameters.load(&parameters);
		}
	}
}

/* The online actions are not available when the lobby opened the screen. */
// @retail 0x2346c8
void c_postgame_versus_list::handle_item(s_controller_reference **controller, long *item)
{
	if (!is_lobby_review)
	{
		c_postgame_statistics_list::handle_item(controller, item);
	}
}

/* The texts take a pale gray tone of the team's color, the bitmap the color itself. */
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
	hsv.value = k_team_text_value;
	color3f color;

	hue_to_red_green_blue(&hsv, &color);
	if (name)
	{
		name->widget_get_text_buffer()->set_text(g_postgame_teams[row].name);
		name->color = color;
	}
	if (place)
	{
		place->widget_get_text_buffer()->set_text(g_postgame_teams[row].place);
		place->color = color;
	}
	if (score)
	{
		score->widget_get_text_buffer()->set_text(g_postgame_teams[row].score);
		score->color = color;
	}
	if (bitmap)
	{
		bitmap->color = bitmap_color;
		bitmap->is_visible = true;
	}
}

/* A buffer that strings of the screen's string list load into. */
struct s_string_buffer
{
	word text[k_postgame_text_capacity];
	void load(c_widget *screen, long handle) { screen->screen_get_string(handle, text); }
};

/* Writes the name, place and score, and the two statistics of the game type; the average life in slayer is
   written as minutes and seconds. The equal branches for each game type are written this way to match the
   original's code. */
// @retail 0x2342e9
void c_postgame_player_scores_list::fill_row(c_ui_widget *item, long row)
{
	c_ui_widget *header = item->find_child(_ui_widget_group, 0, false);
	c_ui_widget *name = header->find_child(_ui_widget_label, 0, false);
	c_ui_widget *standing_label = header->find_child(_ui_widget_label, 1, false);
	c_ui_widget *score_label = header->find_child(_ui_widget_label, 4, false);
	c_ui_widget *primary_label = header->find_child(_ui_widget_label, 2, false);
	c_ui_widget *secondary_label = header->find_child(_ui_widget_label, 3, false);

	show_row(row, item);
	if (name)
	{
		name->widget_get_text_buffer()->set_text(g_postgame_players[row].name);
	}
	if (standing_label)
	{
		standing_label->widget_get_text_buffer()->set_text(g_postgame_players[row].standing_text);
	}
	if (score_label)
	{
		score_label->widget_get_text_buffer()->set_text(g_postgame_players[row].score_text);
	}
	if (primary_label && secondary_label)
	{
		s_string_buffer format;
		word primary_text[k_postgame_text_capacity];
		word secondary_text[k_postgame_text_capacity];
		long primary_value = 0;
		long secondary_value = 0;

		format.text[0] = 0;
		primary_text[0] = 0;
		secondary_text[0] = 0;
		if (g_postgame_statistics_game_type == _match_engine_slayer)
		{
			primary_value = g_postgame_players[row].primary_mode_statistic;
			secondary_value = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == _match_engine_capture_the_flag)
		{
			primary_value = g_postgame_players[row].primary_mode_statistic;
			secondary_value = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == _match_engine_oddball)
		{
			primary_value = g_postgame_players[row].primary_mode_statistic;
			secondary_value = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == _match_engine_king_of_the_hill)
		{
			primary_value = g_postgame_players[row].primary_mode_statistic;
			secondary_value = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == _match_engine_juggernaut)
		{
			primary_value = g_postgame_players[row].primary_mode_statistic;
			secondary_value = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == _match_engine_territories)
		{
			primary_value = g_postgame_players[row].primary_mode_statistic;
			secondary_value = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == _match_engine_assault)
		{
			primary_value = g_postgame_players[row].primary_mode_statistic;
			secondary_value = g_postgame_players[row].secondary_mode_statistic;
		}
		if (g_postgame_statistics_game_type == _match_engine_slayer)
		{
			format.load((c_widget *)get_screen(), _postgame_text_average_life_format);
			unicode_string_format(primary_text, format.text, primary_value / k_seconds_per_minute, primary_value % k_seconds_per_minute);
		}
		else
		{
			unicode_string_format(primary_text, (const word *)L"%d", primary_value);
		}
		unicode_string_format(secondary_text, (const word *)L"%d", secondary_value);
		primary_label->widget_get_text_buffer()->set_text(primary_text);
		secondary_label->widget_get_text_buffer()->set_text(secondary_text);
	}
}

/* Shows the player's kills, assists, deaths and suicides in separate columns. */
// @retail 0x234527
void c_postgame_combat_totals_list::fill_row(c_ui_widget *item, long row)
{
	word text[k_postgame_text_capacity];
	c_ui_widget *header;
	c_ui_widget *name;
	c_ui_widget *kills_label;
	c_ui_widget *assists_label;
	c_ui_widget *deaths_label;
	c_ui_widget *suicides_label;

	text[0] = 0;
	header = item->find_child(_ui_widget_group, 0, false);
	name = header->find_child(_ui_widget_label, 0, false);
	kills_label = header->find_child(_ui_widget_label, 1, false);
	assists_label = header->find_child(_ui_widget_label, 2, false);
	deaths_label = header->find_child(_ui_widget_label, 3, false);
	suicides_label = header->find_child(_ui_widget_label, 4, false);
	show_row(row, item);
	if (name)
	{
		name->widget_get_text_buffer()->set_text(g_postgame_players[row].name);
	}
	if (kills_label)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].kills);
		kills_label->widget_get_text_buffer()->set_text(text);
	}
	if (assists_label)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].assisted_kills);
		assists_label->widget_get_text_buffer()->set_text(text);
	}
	if (deaths_label)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].times_killed);
		deaths_label->widget_get_text_buffer()->set_text(text);
	}
	if (suicides_label)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].self_kills);
		suicides_label->widget_get_text_buffer()->set_text(text);
	}
}

/* Writes how often the selected player killed the row's player, and the reverse. Without a selection the
   first player counts as selected. */
// @retail 0x2346d9
void c_postgame_versus_list::fill_row(c_ui_widget *item, long row)
{
	word text[k_postgame_text_capacity];
	c_ui_widget *header;
	c_ui_widget *name;
	c_ui_widget *killed;
	c_ui_widget *killed_by;
	long selected_row;

	text[0] = 0;
	header = item->find_child(_ui_widget_group, 0, false);
	name = header->find_child(_ui_widget_label, 0, false);
	killed = header->find_child(_ui_widget_label, 1, false);
	killed_by = header->find_child(_ui_widget_label, 2, false);
	if (get_focused_datum() != NONE)
	{
		selected_row = get_focused_datum() & k_datum_index_mask;
	}
	else
	{
		selected_row = 0;
	}
	show_row(row, item);
	if (name)
	{
		name->widget_get_text_buffer()->set_text(g_postgame_players[row].name);
	}
	if (killed)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[selected_row].kills_against_player[row]);
		killed->widget_get_text_buffer()->set_text(text);
	}
	if (killed_by)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].kills_against_player[selected_row]);
		killed_by->widget_get_text_buffer()->set_text(text);
	}
}

/* Shows the player's name and total medal count. Only bits 23 through 0 have names here.
   The list shows up to eight of them, starting at bit 23. */
// @retail 0x23482c
void c_postgame_medals_list::fill_row(c_ui_widget *item, long row)
{
	c_ui_widget *header = item->find_child(_ui_widget_group, 0, false);
	c_ui_widget *name = header->find_child(_ui_widget_label, 0, false);
	c_ui_widget *count_text = header->find_child(_ui_widget_label, 1, false);
	c_ui_widget *medals_text = header->find_child(_ui_widget_label, 2, false);
	word text[k_postgame_text_capacity];

	show_row(row, item);
	if (name)
	{
		name->widget_get_text_buffer()->set_text(g_postgame_players[row].name);
	}
	if (count_text)
	{
		text[0] = 0;
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].medal_count);
		count_text->widget_get_text_buffer()->set_text(text);
	}
	if (medals_text)
	{
		if (g_postgame_players[row].medals)
		{
			s_string_buffer medal_name;
			long shown;
			long medal;

			medal_name.text[0] = 0;
			text[0] = 0;
			shown = 0;
			/* the names of the medals, in the order of the bits */
			long string_ids[k_displayed_medal_kind_count] =
			{
				_postgame_medal_text_multiple_kill_2,
				_postgame_medal_text_multiple_kill_3,
				_postgame_medal_text_multiple_kill_4,
				_postgame_medal_text_multiple_kill_5,
				_postgame_medal_text_multiple_kill_6,
				_postgame_medal_text_multiple_kill_7_or_more,
				_postgame_medal_text_sniper_kill,
				_postgame_medal_text_collision_kill,
				_postgame_medal_text_bash_kill,
				_postgame_medal_text_stealth_kill,
				_postgame_medal_text_killed_vehicle,
				_postgame_medal_text_boarded_vehicle,
				_postgame_medal_text_grenade_stick,
				_postgame_medal_text_5_kills_in_a_row,
				_postgame_medal_text_10_kills_in_a_row,
				_postgame_medal_text_15_kills_in_a_row,
				_postgame_medal_text_20_kills_in_a_row,
				_postgame_medal_text_25_kills_in_a_row,
				_postgame_medal_text_ctf_flag_grab,
				_postgame_medal_text_ctf_flag_carrier_kill,
				_postgame_medal_text_ctf_flag_returned,
				_postgame_medal_text_ctf_bomb_planted,
				_postgame_medal_text_ctf_bomb_carrier_kill,
				_postgame_medal_text_ctf_bomb_defused
			};
			for (medal = k_last_displayed_medal_index; medal >= 0 && shown < k_maximum_displayed_medals; medal--)
			{
				if (g_postgame_players[row].medals & (1 << medal))
				{
					if (shown)
					{
						unicode_string_append(text, (const word *)L" ", k_postgame_text_capacity);
						text[k_postgame_text_limit] = 0;
					}
					medal_name.load((c_widget *)get_screen(), string_ids[medal]);
					unicode_string_append(text, medal_name.text, k_postgame_text_capacity);
					shown++;
					text[k_postgame_text_limit] = 0;
				}
			}
			if (shown > 0)
			{
				medals_text->widget_get_text_buffer()->set_text(text);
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
	word percent_text[k_postgame_text_capacity];

	text.text[0] = 0;
	c_ui_widget *header = item->find_child(_ui_widget_group, 0, false);
	c_ui_widget *name = header->find_child(_ui_widget_label, 0, false);
	c_ui_widget *hits_label = header->find_child(_ui_widget_label, 1, false);
	c_ui_widget *shots_label = header->find_child(_ui_widget_label, 2, false);
	c_ui_widget *accuracy_label = header->find_child(_ui_widget_label, 3, false);
	c_ui_widget *headshots_label = header->find_child(_ui_widget_label, 4, false);
	show_row(row, item);
	if (name)
	{
		name->widget_get_text_buffer()->set_text(g_postgame_players[row].name);
	}
	if (hits_label)
	{
		unicode_string_format(text.text, (const word *)L"%d", g_postgame_players[row].shots_hit);
		hits_label->widget_get_text_buffer()->set_text(text.text);
	}
	if (shots_label)
	{
		unicode_string_format(text.text, (const word *)L"%d", g_postgame_players[row].shots_fired);
		shots_label->widget_get_text_buffer()->set_text(text.text);
	}
	if (accuracy_label)
	{
		long percentage;

		percent_text[0] = 0;
		percentage = 0;
		if (g_postgame_players[row].shots_fired > 0)
		{
			percentage = (long)((real)g_postgame_players[row].shots_hit * k_percent_scale / (real)g_postgame_players[row].shots_fired);
		}
		text.load((c_widget *)get_screen(), _postgame_text_accuracy_format);
		unicode_string_format(percent_text, text.text, percentage);
		accuracy_label->widget_get_text_buffer()->set_text(percent_text);
	}
	if (headshots_label)
	{
		unicode_string_format(text.text, (const word *)L"%d", g_postgame_players[row].head_hits);
		headshots_label->widget_get_text_buffer()->set_text(text.text);
	}
}

// @retail 0x2337e9
c_postgame_team_standings_tab::c_postgame_team_standings_tab(long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(user_flags)
{
}

// @retail 0x233892
c_postgame_player_scores_tab::c_postgame_player_scores_tab(long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(screen_id == _postgame_screen_lobby_review, user_flags)
{
}

// @retail 0x233a41
c_postgame_combat_totals_tab::c_postgame_combat_totals_tab(long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(screen_id == _postgame_screen_lobby_review, user_flags)
{
}

// @retail 0x233b44
c_postgame_versus_tab::c_postgame_versus_tab(long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(screen_id == _postgame_screen_lobby_review, user_flags)
{
}

// @retail 0x233bf8
c_postgame_medals_tab::c_postgame_medals_tab(long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(screen_id == _postgame_screen_lobby_review, user_flags)
{
}

// @retail 0x233cac
c_postgame_accuracy_tab::c_postgame_accuracy_tab(long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	list(screen_id == _postgame_screen_lobby_review, user_flags)
{
}

// @retail 0x2332a7 destructor c_postgame_team_standings_tab
// @retail 0x233ce9 deleting c_postgame_team_standings_tab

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

	{
		if (tab != 0 && tab == screen->tab_bar.focused)
		{
			long row = widget_item(item)->datum_index & k_datum_index_mask;

			if (row >= 0 && row < count)
			{
				fill_row(item, row);
				if (!row_kind)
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
}

/* A random number from lower up to, but not including, upper; it uses the seed that is not deterministic. */
__forceinline short postgame_random_range(short lower, short upper)
{
	dword *seed = &g_random_seeds->seed;
	*seed = *seed * k_random_multiplier + k_random_increment;
	return lower + (short)(((upper - lower) * (*seed >> k_random_shift)) >> k_random_shift);
}

// @retail 0x2331a2
c_postgame_statistics_screen::c_postgame_statistics_screen(long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	tab_bar(user_flags),
	tab1(screen_id, channel, window_slot, user_flags),
	tab2(screen_id, channel, window_slot, user_flags),
	tab3(screen_id, channel, window_slot, user_flags),
	tab4(screen_id, channel, window_slot, user_flags),
	tab5(screen_id, channel, window_slot, user_flags),
	tab6(screen_id, channel, window_slot, user_flags),
	is_lobby_review(false),
	start_time(0),
	value5ef8(postgame_random_range(0, 15000))
{
	is_lobby_review = screen_id == _postgame_screen_lobby_review;
}

// @retail 0x2332bc destructor c_postgame_statistics_screen
// @retail 0x233289 deleting c_postgame_statistics_screen

// Creates the statistics screen that opens after a game and queues it in its window.
// @retail 0x23334f
c_ui_screen *__stdcall postgame_create_match_report(s_screen_parameters *parameters)
{
	c_postgame_statistics_screen *screen = new c_postgame_statistics_screen(_postgame_screen_match_report, parameters->channel, parameters->window_slot, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// Creates the statistics screen that the lobby opens for the last game, without voice icons and online
// actions.
// @retail 0x233395
c_ui_screen *__stdcall postgame_last_game_statistics_screen_load(s_screen_parameters *parameters)
{
	c_postgame_statistics_screen *screen = new c_postgame_statistics_screen(_postgame_screen_lobby_review, parameters->channel, parameters->window_slot, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

/* Always returns the match report loader, even for a lobby review screen. */
// @retail 0x232d4e
screen_load_proc c_postgame_statistics_screen::get_load_proc()
{
	return postgame_create_match_report;
}

/* Gives all six tabs a chance to prepare before the window gives the statistics screen focus. */
// @retail 0x2333dd
void c_postgame_statistics_screen::before_load()
{
	c_ui_screen *tab;

	tab = &tab1;
	tab->before_load();
	tab = &tab2;
	tab->before_load();
	tab = &tab3;
	tab->before_load();
	tab = &tab4;
	tab->before_load();
	tab = &tab5;
	tab->before_load();
	tab = &tab6;
	tab->before_load();
}

/* Builds the tabs with their lists. The team standings show first, or the player scores in a game without
   teams, where the first tab is hidden. */
// @retail 0x233423
void c_postgame_statistics_screen::load(void *parameters)
{
	/* The lookup records missing screen IDs; kept volatile for the unused result to match the original's code. */
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		&tab_bar,
		k_postgame_tab_count,
		{
			{ 0, 0, &tab1.list, 0 },
			{ 0, 0, &tab2.list, 0 },
			{ 0, 0, &tab3.list, 0 },
			{ 0, 0, &tab4.list, 0 },
			{ 0, 0, &tab5.list, 0 },
			{ 0, 0, &tab6.list, 0 }
		}
	};
	c_ui_screen *tab;

	tab_bar.add_child(&tab1);
	tab_bar.add_child(&tab2);
	tab_bar.add_child(&tab3);
	tab_bar.add_child(&tab4);
	tab_bar.add_child(&tab5);
	tab_bar.add_child(&tab6);
	build(&layout);
	c_ui_widget::initialize();
	tab = &tab1;
	tab->load(0);
	tab = &tab2;
	tab->load(0);
	tab = &tab3;
	tab->load(0);
	tab = &tab4;
	tab->load(0);
	tab = &tab5;
	tab->load(0);
	tab = &tab6;
	tab->load(0);
	start_time = network_clock_now();
	if (tab1.parent)
	{
		if (g_postgame_team_count > 0)
		{
			tab = &tab1;
			tab->focus_first_child(&tab1.list);
			tab_bar.focused = tab;
		}
		else
		{
			tab = &tab2;
			tab->focus_first_child(&tab2.list);
			tab_bar.focused = tab;
			tab1.is_visible = false;
		}
	}
	else
	{
		start_animation(_widget_animation_close_forward);
	}
}

/* Shows the empty-list message when there are no players. Online player tabs use the first subtitle
   pair unless the lobby is offline or in campaign. All other cases use the second pair. In each pair,
   nonleaders viewing the end of a match get the first prompt and everyone else gets the second. */
// @retail 0x2335b7
void c_postgame_statistics_screen::update_tree()
{
	if (tab_bar.focused)
	{
		bool can_leave = !network_session_manager_is_leader() && !is_lobby_review;
		long subtitle_index = 0;
		c_ui_widget *empty_label = 0;
		long string_ids[k_postgame_subtitle_count] =
		{
			_postgame_text_subtitle_online_player_can_leave,
			_postgame_text_subtitle_online_player_default,
			_postgame_text_subtitle_other_can_leave,
			_postgame_text_subtitle_other_default
		};

		if (tab_is_current(&tab1))
		{
			subtitle_index = can_leave ? _postgame_subtitle_other_can_leave : _postgame_subtitle_other_default;
			empty_label = tab1.find_child(_ui_widget_label, _postgame_empty_label_three_column, false);
		}
		else if (tab_is_current(&tab2))
		{
			subtitle_index = !can_leave;
			empty_label = tab2.find_child(_ui_widget_label, _postgame_empty_label_five_column, false);
		}
		else if (tab_is_current(&tab3))
		{
			subtitle_index = !can_leave;
			empty_label = tab3.find_child(_ui_widget_label, _postgame_empty_label_five_column, false);
		}
		else if (tab_is_current(&tab4))
		{
			subtitle_index = !can_leave;
			empty_label = tab4.find_child(_ui_widget_label, _postgame_empty_label_three_column, false);
		}
		else if (tab_is_current(&tab5))
		{
			subtitle_index = !can_leave;
			empty_label = tab5.find_child(_ui_widget_label, _postgame_empty_label_three_column, false);
		}
		else if (tab_is_current(&tab6))
		{
			subtitle_index = !can_leave;
			empty_label = tab6.find_child(_ui_widget_label, _postgame_empty_label_five_column, false);
		}
		if (!online_is_logged_on() || session_lobby_is_campaign() || session_lobby_is_offline())
		{
			if (subtitle_index < k_subtitle_pair_size)
			{
				subtitle_index += k_subtitle_pair_size;
			}
		}
		subtitle.widget_text_set_from_screen(string_ids[subtitle_index]);
		if (empty_label)
		{
			empty_label->is_visible = g_postgame_player_count <= 0;
		}
	}
	c_ui_widget::update_tree();
}

// @retail 0x233786
bool __stdcall postgame_on_leave_confirmed(long controller_index)
{
	session_lobby_leave_both(false);
	return true;
}

/* A press of B or Back closes the screen that the lobby opened, takes the party back to the lobby
   when the user leads it, and else asks whether to leave the game. */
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
			start_animation(_widget_animation_close_forward);
		}
		else if (is_leader)
		{
			session_party_return_to_lobby();
		}
		else
		{
			dialog_choice_show(_window_channel_3, _postgame_dialog_leave_game, k_window_channel_shared_window, 1 << event->controller_index, postgame_on_leave_confirmed, 0, 0);
		}
		result = true;
		break;
	}
	return result;
}

/* Handles B and Back through handle_back, then still forwards the event to c_ui_screen::handle_event. */
// @retail 0x2336ef
bool c_postgame_statistics_screen::handle_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		handle_back(event);
	}
	return c_ui_screen::handle_event(event);
}

/* Outside lobby review, a black overlay covers the widgets for two seconds and fades over the next two. */
// @retail 0x23370e
void c_postgame_statistics_screen::after_render(void *window)
{
	if (!is_lobby_review)
	{
		long elapsed = network_clock_elapsed(start_time);
		dword color;

		if (elapsed <= k_postgame_fade_delay_ms)
		{
			color = k_color_opaque_black;
		}
		else
		{
			long fade = elapsed - k_postgame_fade_delay_ms;

			if (fade < 0)
			{
				fade = 0;
			}
			else if (fade > k_postgame_fade_duration_ms)
			{
				fade = k_postgame_fade_duration_ms;
			}
			color = real_to_long((1.0f - (real)fade * k_postgame_fade_rate) * k_color_alpha_scale) << k_color_alpha_shift;
		}
		((c_render_window *)window)->window_fill_background(color);
	}
}
