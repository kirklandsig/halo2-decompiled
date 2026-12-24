// @flags /O1 /Oi /arch:SSE /Gr
/* POSTGAME_STATISTICS.CPP: the postgame statistics (the "pcr", the
   postgame carnage report).

   The screen (vtable 0x4596e0) is a tab bar over six tabs. Each tab is a
   screen with one list of the players' statistics: the tabs of the vtables
   0x4593c0, 0x459890, 0x4597b0, 0x459430, 0x459900 and 0x459820 share every
   slot but the one that builds them, which titles their texts, and their
   lists (vtables 0x459750, 0x459680, 0x459620, 0x4595c0, 0x459500 and
   0x4594a0) share every slot of their base (vtable 0x459560) but the one
   that fills a row. */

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

bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);
long network_clock_now(void);
long network_clock_elapsed(long time);
bool network_session_manager_is_leader(void);
void session_lobby_leave_both(bool close);
void session_party_return_to_lobby(void);
bool session_lobby_is_campaign(void);
bool session_lobby_is_offline(void);
bool online_is_logged_on();
bool player_slot_is_guest(long player);
void player_slot_get_online_user(long player, dword *out);
long ui_definition_get_screen_tag(long screen_id);
void unicode_string_to_ascii(const word *source, char *destination, long maximum_count);
void *__stdcall user_interface_memory_allocate(unsigned int size);
long session_active_find_xuid(XUID const *xuid);
bool voice_port_flag0_only(long port);
bool voice_player_is_speaking(long player_index);
struct s_picture_widget_view;
void bitmap_widget_set_frame(s_picture_widget_view *widget, short index);
c_ui_screen *__stdcall screen_load_none(s_screen_parameters *parameters);
c_ui_screen *__stdcall postgame_create_match_report(s_screen_parameters *parameters);
/* the item's bitmap hides (network_session_screens.cpp) */
void player_list_item_hide_voice_icon(c_ui_widget *item);
word *unicode_string_append(word *destination, const word *source, long maximum_count);
bool network_session_interface_has_user(const XUID *xuid);
long session_party_find_xuid(XUID const *xuid);
bool session_party_player_is_local(long player_index);
void widget_item_set_value_range(long value, s_widget_item *item);
void widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count);

/* what the name lookups take: a player (type 1) */
struct s_name_request
{
	long type;
	s_id_triplet id;
	char name[16];
	byte unknown20[0x78 - 0x20];
};

void __stdcall window_manager_set_target_player(s_name_request *request, long flag);

struct s_player_ref
{
	byte unknown00[4];
	long player;
};

/* the players of the statistics, and how many there are */
// @retail 0x232d54
s_postgame_player::s_postgame_player()
{
	name[0] = 0;
	team_name[0] = 0;
	standing_text[0] = 0;
}

long g_postgame_player_count;
/* the count of the first tab's rows */
long g_postgame_team_count;

/* the base of the lists (vtable 0x459560) */
class c_postgame_statistics_list : public c_ui_item_list
{
public:
	c_postgame_statistics_list(bool value8a0, long count, long value8a8, word user_flags);

	/* folded with c_legalese_acceptance_list's (user_interface_list_methods.cpp) */
	virtual void *get_item_data() { return items; }
	/* folded with c_matchmaking_list's (user_interface_list_methods.cpp) */
	virtual long get_item_count() { return 0x10; }
	virtual void v20(c_ui_widget *item, long unused);
	virtual bool v21(c_ui_widget *item);
	/* fills the item with the row (pure in retail) */
	virtual void fill_row(c_ui_widget *item, long row) = 0;
	virtual void handle_item(s_controller_reference **controller, long *item);

	void show_row(long row, c_ui_widget *item);

	c_ui_list_entry items[0x10];
	c_list_item_handler handler;
	bool selection_disabled;
	long count;
	long row_kind;
};

class c_postgame_team_standings_list : public c_postgame_statistics_list
{
public:
	c_postgame_team_standings_list(word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

class c_postgame_player_scores_list : public c_postgame_statistics_list
{
public:
	c_postgame_player_scores_list(bool value8a0, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

class c_postgame_combat_totals_list : public c_postgame_statistics_list
{
public:
	c_postgame_combat_totals_list(bool value8a0, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

class c_postgame_versus_list : public c_postgame_statistics_list
{
public:
	c_postgame_versus_list(bool value8ac, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
	virtual void handle_item(s_controller_reference **controller, long *item);

	bool is_saved_film;
};

class c_postgame_medals_list : public c_postgame_statistics_list
{
public:
	c_postgame_medals_list(bool value8a0, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

class c_postgame_accuracy_list : public c_postgame_statistics_list
{
public:
	c_postgame_accuracy_list(bool value8a0, word user_flags);

	virtual void fill_row(c_ui_widget *item, long row);
};

/* the tabs: a press is the base widget's (slot 10 is folded), and they cannot
   be created on their own (slot 26: this tab's get_load_proc is the marked one,
   and the other five declare the same body, which the link folds onto it) */
class c_postgame_team_standings_tab : public c_ui_screen
{
public:
	c_postgame_team_standings_tab(long screen_id, long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	c_postgame_team_standings_list list;
};

class c_postgame_player_scores_tab : public c_ui_screen
{
public:
	c_postgame_player_scores_tab(long screen_id, long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	c_postgame_player_scores_list list;
};

class c_postgame_combat_totals_tab : public c_ui_screen
{
public:
	c_postgame_combat_totals_tab(long screen_id, long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	c_postgame_combat_totals_list list;
};

class c_postgame_versus_tab : public c_ui_screen
{
public:
	c_postgame_versus_tab(long screen_id, long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	c_postgame_versus_list list;
};

class c_postgame_medals_tab : public c_ui_screen
{
public:
	c_postgame_medals_tab(long screen_id, long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	c_postgame_medals_list list;
};

class c_postgame_accuracy_tab : public c_ui_screen
{
public:
	c_postgame_accuracy_tab(long screen_id, long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc() { return screen_load_none; }

	c_postgame_accuracy_list list;
};

/* the postgame statistics screen (vtable 0x4596e0) */
class c_postgame_statistics_screen : public c_ui_screen
{
public:
	c_postgame_statistics_screen(long screen_id, long a, long b, word user_flags);

	virtual void v3();
	virtual bool v10(s_widget_event *event);
	virtual void v17();
	virtual void v18(void *parameters);
	virtual void v23(void *window);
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
	/* opened from the saved film (screen 0xb9) */
	bool is_saved_film;
	long start_time;
	long value5ef8;
};

/* the game engine of the game the statistics are for */
long g_postgame_statistics_game_type;

/* the tabs cannot be created on their own: their create function makes no screen */
// @retail 0x232d48
screen_load_proc c_postgame_team_standings_tab::get_load_proc()
{
	return screen_load_none;
}

// @retail 0x23381b
void c_postgame_team_standings_tab::v18(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *heading1;
	c_label_widget_base *heading2;

	c_ui_widget::v1();
	title = (c_label_widget_base *)find_child(6, 0, false);
	heading1 = (c_label_widget_base *)find_child(6, 1, false);
	heading2 = (c_label_widget_base *)find_child(6, 2, false);
	if (title)
	{
		title->widget_text_set_from_screen(0x4000278);
		title->is_visible = true;
	}
	if (heading1)
	{
		heading1->widget_text_set_from_screen(0x5000733);
		heading1->is_visible = true;
	}
	if (heading2)
	{
		heading2->widget_text_set_from_screen(0x5000735);
		heading2->is_visible = true;
	}
}

// @retail 0x233b81
void c_postgame_versus_tab::v18(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *heading1;
	c_label_widget_base *heading2;

	c_ui_widget::v1();
	title = (c_label_widget_base *)find_child(6, 0, false);
	heading1 = (c_label_widget_base *)find_child(6, 1, false);
	heading2 = (c_label_widget_base *)find_child(6, 2, false);
	if (title)
	{
		title->widget_text_set_from_screen(0x6000734);
		title->is_visible = true;
	}
	if (heading1)
	{
		heading1->widget_text_set_from_screen(0xa00073a);
		heading1->is_visible = true;
	}
	if (heading2)
	{
		heading2->widget_text_set_from_screen(0xd00073b);
		heading2->is_visible = true;
	}
}

// @retail 0x233c35
void c_postgame_medals_tab::v18(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *heading1;
	c_label_widget_base *heading2;

	c_ui_widget::v1();
	title = (c_label_widget_base *)find_child(6, 0, false);
	heading1 = (c_label_widget_base *)find_child(6, 1, false);
	heading2 = (c_label_widget_base *)find_child(6, 2, false);
	if (title)
	{
		title->widget_text_set_from_screen(0x6000734);
		title->is_visible = true;
	}
	if (heading1)
	{
		heading1->widget_text_set_from_screen(0xc00073f);
		heading1->is_visible = true;
	}
	if (heading2)
	{
		heading2->widget_text_set_from_screen(0xa000740);
		heading2->is_visible = true;
	}
}

// @retail 0x233a7e
void c_postgame_combat_totals_tab::v18(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *heading1;
	c_label_widget_base *heading2;
	c_label_widget_base *heading3;
	c_label_widget_base *heading4;

	c_ui_widget::v1();
	title = (c_label_widget_base *)find_child(6, 0, false);
	heading1 = (c_label_widget_base *)find_child(6, 1, false);
	heading2 = (c_label_widget_base *)find_child(6, 2, false);
	heading3 = (c_label_widget_base *)find_child(6, 3, false);
	heading4 = (c_label_widget_base *)find_child(6, 4, false);
	if (title)
	{
		title->widget_text_set_from_screen(0x6000734);
		title->is_visible = true;
	}
	if (heading1)
	{
		heading1->widget_text_set_from_screen(0x5000739);
		heading1->is_visible = true;
	}
	if (heading2)
	{
		heading2->widget_text_set_from_screen(0x7000737);
		heading2->is_visible = true;
	}
	if (heading3)
	{
		heading3->widget_text_set_from_screen(0x6000738);
		heading3->is_visible = true;
	}
	if (heading4)
	{
		heading4->widget_text_set_from_screen(0x800073c);
		heading4->is_visible = true;
	}
}

// @retail 0x233d07
void c_postgame_accuracy_tab::v18(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *heading1;
	c_label_widget_base *heading2;
	c_label_widget_base *heading3;
	c_label_widget_base *heading4;

	c_ui_widget::v1();
	title = (c_label_widget_base *)find_child(6, 0, false);
	heading1 = (c_label_widget_base *)find_child(6, 1, false);
	heading2 = (c_label_widget_base *)find_child(6, 2, false);
	heading3 = (c_label_widget_base *)find_child(6, 3, false);
	heading4 = (c_label_widget_base *)find_child(6, 4, false);
	if (title)
	{
		title->widget_text_set_from_screen(0x6000734);
		title->is_visible = true;
	}
	if (heading1)
	{
		heading1->widget_text_set_from_screen(0x900075a);
		heading1->is_visible = true;
	}
	if (heading2)
	{
		heading2->widget_text_set_from_screen(0xb00075b);
		heading2->is_visible = true;
	}
	if (heading3)
	{
		heading3->widget_text_set_from_screen(0xe00075c);
		heading3->is_visible = true;
	}
	if (heading4)
	{
		heading4->widget_text_set_from_screen(0xa00075d);
		heading4->is_visible = true;
	}
}

// @retail 0x2338cf
void c_postgame_player_scores_tab::v18(void *parameters)
{
	c_label_widget_base *title;
	c_label_widget_base *heading1;
	c_label_widget_base *heading2;
	c_label_widget_base *column1;
	c_label_widget_base *column2;

	c_ui_widget::v1();
	title = (c_label_widget_base *)find_child(6, 0, false);
	heading1 = (c_label_widget_base *)find_child(6, 1, false);
	heading2 = (c_label_widget_base *)find_child(6, 4, false);
	column1 = (c_label_widget_base *)find_child(6, 2, false);
	column2 = (c_label_widget_base *)find_child(6, 3, false);
	if (title)
	{
		title->widget_text_set_from_screen(0x6000734);
		title->is_visible = true;
	}
	if (heading1)
	{
		heading1->widget_text_set_from_screen(0x5000733);
		heading1->is_visible = true;
	}
	if (heading2)
	{
		heading2->widget_text_set_from_screen(0x5000735);
		heading2->is_visible = true;
	}
	if (column1 && column2)
	{
		if (g_postgame_statistics_game_type == 2)
		{
			column1->widget_text_set_from_screen(0x8000723);
			column2->widget_text_set_from_screen(0xa000724);
		}
		else if (g_postgame_statistics_game_type == 1)
		{
			column1->widget_text_set_from_screen(0xa000725);
			column2->widget_text_set_from_screen(0xc000726);
		}
		else if (g_postgame_statistics_game_type == 3)
		{
			column1->widget_text_set_from_screen(0xd00072a);
			column2->widget_text_set_from_screen(0xf00072b);
		}
		else if (g_postgame_statistics_game_type == 4)
		{
			column1->widget_text_set_from_screen(0xd000728);
			column2->widget_text_set_from_screen(0xf000729);
		}
		else if (g_postgame_statistics_game_type == 7)
		{
			column1->widget_text_set_from_screen(0xc00072d);
			column2->widget_text_set_from_screen(0xd00072e);
		}
		else if (g_postgame_statistics_game_type == 8)
		{
			column1->widget_text_set_from_screen(0xb00072f);
			column2->widget_text_set_from_screen(0xa000730);
		}
		else if (g_postgame_statistics_game_type == 9)
		{
			column1->widget_text_set_from_screen(0xa000731);
			column2->widget_text_set_from_screen(0xa000732);
		}
		column1->is_visible = true;
		column2->is_visible = true;
	}
}

// @retail 0x232d67
s_postgame_team::s_postgame_team()
{
	name[0] = 0;
	score[0] = 0;
	place[0] = 0;
}


bool game_engine_is_active();
bool game_engine_is_team_game();
void game_results_list_players_and_teams(long *devices, long *device_count, long *entry_count, long *entries);
long game_results_get_game_type();
struct s_event_name_buffer
{
	word text[0x100];
	void game_engine_event_player_name(long player_index);
	void game_engine_event_team_name(long team);
};
void unicode_string_copy(word *destination, word const *source, long maximum_count);
long game_results_get_team_score(long index);
void game_engine_score_to_text(long value, word *text);
long game_results_get_team_standing(long index);
void game_engine_get_standing_text(long index, word *buffer);
long game_results_get_player_versus_statistic(long a, long b, long c);
long game_results_get_player_medal_count(long a, long b);
void *game_results_get_player_name(long index);
long game_results_get_player_score(long index);
long game_results_get_statistic(long a, long c, long b);
long game_results_get_player_standing(long index);
long game_results_get_player_team(long index);
bool session_hopper_has_party_limits();
long game_results_get_player_level(long index);
void game_results_get_player_appearance(long index, s_input_vector *out);
void *game_results_get_player_identifier(long index);
long game_results_get_player_category_statistic(long a, long b, long c);

// Collects final standings, scores, kills, medals and shooting statistics for the postgame tabs.
// @retail 0x232d77
void postgame_statistics_build_rows()
{
	if (game_engine_is_active())
	{
		bool teams = game_engine_is_team_game();
		memset(g_postgame_players, 0, sizeof(g_postgame_players));
		memset(g_postgame_teams, 0, sizeof(g_postgame_teams));
		long player_count, team_count;
		long players[16], team_indices[16];
		game_results_list_players_and_teams(players, &player_count, &team_count, team_indices);
		g_postgame_player_count = player_count;
		g_postgame_team_count = team_count;
		g_postgame_statistics_game_type = game_results_get_game_type();
		s_event_name_buffer name;
		word score[0x100], place[0x100];
		if (teams)
		{
			for (long i = 0; i < team_count; i++)
			{
				long team = team_indices[i];
				name.text[0] = 0;
				score[0] = 0;
				place[0] = 0;
				name.game_engine_event_team_name(team);
				unicode_string_copy(g_postgame_teams[i].name, name.text, 0x20);
				game_engine_score_to_text(game_results_get_team_score(team), score);
				unicode_string_copy(g_postgame_teams[i].score, score, 0x10);
				g_postgame_teams[i].standing = (short)game_results_get_team_standing(team);
				g_postgame_teams[i].color_index = (short)team;
				game_engine_get_standing_text(g_postgame_teams[i].standing, place);
				unicode_string_copy(g_postgame_teams[i].place, place, 0x10);
			}
		}
		for (long row = 0; row < g_postgame_player_count; row++)
		{
			long player = players[row];
			place[0] = 0;
			score[0] = 0;
			for (long column = 0; column < g_postgame_player_count; column++)
				g_postgame_players[row].values[column] = game_results_get_player_versus_statistic(player, players[column], 0);
			g_postgame_players[row].medal_count = 0;
			g_postgame_players[row].medals = 0;
			bool group13 = false, group0 = false;
			for (long medal = 31; medal >= 0; medal--)
			{
				long count = game_results_get_player_medal_count(player, medal);
				if (count > 0)
				{
					if (medal <= 17 && medal >= 13)
					{
						if (!group13)
						{
							group13 = true;
							g_postgame_players[row].medals |= 1 << medal;
						}
					}
					else if (medal <= 5 && medal >= 0)
					{
						if (!group0)
						{
							group0 = true;
							g_postgame_players[row].medals |= 1 << medal;
						}
					}
					else
						g_postgame_players[row].medals |= 1 << medal;
					g_postgame_players[row].medal_count += count;
				}
			}
			unicode_string_copy(g_postgame_players[row].name, (word *)game_results_get_player_name(player), 0x20);
			game_engine_score_to_text(game_results_get_player_score(player), place);
			unicode_string_copy(g_postgame_players[row].team_name, place, 0x10);
			g_postgame_players[row].kills = game_results_get_statistic(player, NONE, 7);
			g_postgame_players[row].times_killed = game_results_get_statistic(player, NONE, 9);
			g_postgame_players[row].assisted_kills = game_results_get_statistic(player, NONE, 8);
			g_postgame_players[row].self_kills = game_results_get_statistic(player, NONE, 11);
			g_postgame_players[row].standing = (short)game_results_get_player_standing(player);
			g_postgame_players[row].team_index = (short)(teams ? game_results_get_player_team(player) : NONE);
			g_postgame_players[row].has_no_team = game_results_get_player_team(player) == NONE;
			g_postgame_players[row].level = session_hopper_has_party_limits() ? game_results_get_player_level(player) : NONE;
			game_results_get_player_appearance(player, (s_input_vector *)g_postgame_players[row].appearance);
			game_engine_get_standing_text(g_postgame_players[row].standing, score);
			unicode_string_copy(g_postgame_players[row].standing_text, score, 0x10);
			g_postgame_players[row].id = *(s_id_triplet *)game_results_get_player_identifier(player);
			if (g_postgame_statistics_game_type == 2)
			{
				long deaths = game_results_get_statistic(player, NONE, 9) + 1;
				long divisor = deaths > 1 ? deaths : 1;
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, 13) / divisor;
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, 12);
			}
			else if (g_postgame_statistics_game_type == 1)
			{
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, 16);
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, 15);
			}
			else if (g_postgame_statistics_game_type == 3)
			{
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, 26);
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, 25);
			}
			else if (g_postgame_statistics_game_type == 4)
			{
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, 28);
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, 27);
			}
			else if (g_postgame_statistics_game_type == 7)
			{
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, 38);
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, 39);
			}
			else if (g_postgame_statistics_game_type == 8)
			{
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, 43);
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, 44);
			}
			else if (g_postgame_statistics_game_type == 9)
			{
				g_postgame_players[row].primary_mode_statistic = game_results_get_statistic(player, NONE, 21);
				g_postgame_players[row].secondary_mode_statistic = game_results_get_statistic(player, NONE, 20);
			}
			g_postgame_players[row].count = 0;
			g_postgame_players[row].value = 0;
			g_postgame_players[row].head_hits = 0;
			long *total_count = &g_postgame_players[row].count;
			long *total_value = &g_postgame_players[row].value;
			long *total_value2 = &g_postgame_players[row].head_hits;
			for (long statistic = 5; statistic < 39; statistic++)
			{
				*total_count += game_results_get_player_category_statistic(player, 4, statistic);
				*total_value += game_results_get_player_category_statistic(player, 5, statistic);
				*total_value2 += game_results_get_player_category_statistic(player, 6, statistic);
			}
		}
	}
}

color3f team_get_color(short team_index);
hsv3f *red_green_blue_to_hue(const color3f *rgb, hsv3f *hsv);
color3f *hue_to_red_green_blue(const hsv3f *hsv, color3f *rgb);

/* the row's player: name, emblem and colours, grey when the player has left */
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
	definition.flags |= 2;
	definition.display_text = (long)g_postgame_players[row].name;
	definition.flags |= 1;
	definition.team_index = g_postgame_players[row].team_index;
	definition.flags |= 4;
	definition.uses_default_colors = g_postgame_players[row].has_no_team;
	definition.flags |= 0x80;
	if (!present)
	{
		grey.red = 0.3f;
		grey.green = 0.3f;
		grey.blue = 0.3f;
		definition.color = grey;
		definition.flags |= 0x200;
	}
	widget_populate_item_groups(&definition, item, 1);
}

/* the player's voice icon on the item */
// @retail 0x233fd5
void postgame_update_voice_icon(c_postgame_statistics_list *list, long row, c_ui_widget *item)
{
	/* Retail passes the unused list pointer before the item on the stack. */
	c_postgame_statistics_list **list_reference = &list;
	c_ui_widget *bitmap = item->find_child(8, 0, false);

	if (bitmap)
	{
		long player = session_active_find_xuid((XUID const *)&g_postgame_players[row].id);

		if (player != NONE)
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
		else
		{
			player_list_item_hide_voice_icon(item);
		}
	}
}

// @retail 0x233dcd abstract
c_postgame_statistics_list::c_postgame_statistics_list(bool value8a0, long count, long value8a8, word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_postgame_statistics_list::handle_item),
	selection_disabled(value8a0),
	count(count),
	row_kind(value8a8)
{
	if (count > 0)
	{
		data = user_interface_data_new("pcr list", count, 4);
		if (data)
		{
			record_pool_activate(data);
			for (long i = 0; i < this->count; i++)
			{
				long index = record_pool_allocate(data);

				if (index != NONE)
				{
					((s_list_item_datum *)data->data)[index & 0xffff].item = (short)i;
				}
			}
		}
	}
	delegate_register(&item_handlers, &handler);
}

// the compiler's thunk for &c_postgame_statistics_list::handle_item, which calls through vtable offset 0x5c
// @retail 0x234c5f vcall 0x5c
// @retail 0x233319 destructor c_postgame_statistics_list
// @retail 0x234509 deleting c_postgame_statistics_list

// @retail 0x233e97
bool c_postgame_statistics_list::v21(c_ui_widget *item)
{
	bool result = false;

	if (selection_disabled == result)
	{
		result = c_ui_item_list::v21(item);
	}
	return result;
}

// Displays each team name, place and score in the team color.
// @retail 0x234169
c_postgame_team_standings_list::c_postgame_team_standings_list(word user_flags) :
	c_postgame_statistics_list(true, g_postgame_team_count, 1, user_flags)
{
}

// Shows each player with their place, score and two statistics selected by the game type.
// @retail 0x2342ac
c_postgame_player_scores_list::c_postgame_player_scores_list(bool value8a0, word user_flags) :
	c_postgame_statistics_list(value8a0 || session_lobby_is_campaign() || session_lobby_is_offline(), g_postgame_player_count, 0, user_flags)
{
}

// Lists kills, assists, deaths and suicides for each player.
// @retail 0x2344cc
c_postgame_combat_totals_list::c_postgame_combat_totals_list(bool value8a0, word user_flags) :
	c_postgame_statistics_list(value8a0 || session_lobby_is_campaign() || session_lobby_is_offline(), g_postgame_player_count, 0, user_flags)
{
}

// Shows how many times the selected player killed each opponent and how often each killed them.
// @retail 0x23469d
c_postgame_versus_list::c_postgame_versus_list(bool value8ac, word user_flags) :
	c_postgame_statistics_list(false, g_postgame_player_count, 0, user_flags),
	is_saved_film(value8ac)
{
}

// Shows each player with their medal count and up to eight medal names.
// @retail 0x2347ef
c_postgame_medals_list::c_postgame_medals_list(bool value8a0, word user_flags) :
	c_postgame_statistics_list(value8a0 || session_lobby_is_campaign() || session_lobby_is_offline(), g_postgame_player_count, 0, user_flags)
{
}

// Shows hits, shots fired, hit percentage and headshots for each player.
// @retail 0x234a5a
c_postgame_accuracy_list::c_postgame_accuracy_list(bool value8a0, word user_flags) :
	c_postgame_statistics_list(value8a0 || session_lobby_is_campaign() || session_lobby_is_offline(), g_postgame_player_count, 0, user_flags)
{
}

c_ui_screen *__stdcall y_menu_select_postgame_player(s_screen_parameters *parameters);

/* a player's choice asks for the player's gamertag card */
// @retail 0x23403c
void c_postgame_statistics_list::handle_item(s_controller_reference **controller, long *item)
{
	long handle = *item;
	long index = handle & 0xffff;

	{
		dword local[0x1c];

		player_slot_get_online_user((*controller)->controller_index, local);
		if (selection_disabled || handle == NONE || !online_is_logged_on() || session_lobby_is_campaign() || session_lobby_is_offline() || player_slot_is_guest((*controller)->controller_index))
		{
			return;
		}
		if (xuid_equal((XUID const *)&g_postgame_players[index].id, (XUID const *)local, false))
		{
			return;
		}
	}
	if (index >= 0 && index < g_postgame_player_count && !(g_postgame_players[index].id.c & 3))
	{
		s_name_request request;
		s_message message;

		message.field_c = 0;
		memset(&request, 0, sizeof(request));
		request.type = 1;
		request.id = g_postgame_players[index].id;
		unicode_string_to_ascii(g_postgame_players[index].name, request.name, 16);
		request.name[15] = 0;
		window_manager_set_target_player(&request, 1);
		if (request.id.b | request.id.a)
		{
			screen_parameters_initialize(&message, 0, 0, 1 << (*controller)->controller_index, 3, 4, (long)y_menu_select_postgame_player);
			message.callback(&message);
		}
	}
}

// @retail 0x2346c8
void c_postgame_versus_list::handle_item(s_controller_reference **controller, long *item)
{
	if (!is_saved_film)
	{
		c_postgame_statistics_list::handle_item(controller, item);
	}
}

/* the first tab's row: the team's name, score and place in its colour */
// @retail 0x23418a
void c_postgame_team_standings_list::fill_row(c_ui_widget *item, long row)
{
	c_ui_widget *name = item->find_child(6, 0, false);
	c_ui_widget *place = item->find_child(6, 1, false);
	c_ui_widget *score = item->find_child(6, 2, false);
	c_ui_widget *bitmap = item->find_child(8, 0, false);
	color3f bitmap_color = team_get_color(g_postgame_teams[row].color_index);
	hsv3f hsv;

	red_green_blue_to_hue(&bitmap_color, &hsv);
	hsv.saturation = 0.20833333f;
	hsv.value = 0.79166669f;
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

/* a string buffer the screen's strings load into */
struct s_string_buffer
{
	word text[0x100];
	void load(c_widget *screen, long handle) { screen->screen_get_string(handle, text); }
};

/* the player's name, team and the game engine's two scores */
// The scores are read under one arm per game type, as the screen's other game-type chains are written, and
// formatted under a second game-type test: retail's game-type 9 test sits after the return (LTCG threads
// the second test along the earlier arms).
// @retail 0x2342e9
void c_postgame_player_scores_list::fill_row(c_ui_widget *item, long row)
{
	c_ui_widget *header = item->find_child(10, 0, false);
	c_ui_widget *name = header->find_child(6, 0, false);
	c_ui_widget *title = header->find_child(6, 1, false);
	c_ui_widget *team = header->find_child(6, 4, false);
	c_ui_widget *score1_text = header->find_child(6, 2, false);
	c_ui_widget *score2_text = header->find_child(6, 3, false);

	show_row(row, item);
	if (name)
	{
		name->widget_get_text_buffer()->set_text(g_postgame_players[row].name);
	}
	if (title)
	{
		title->widget_get_text_buffer()->set_text(g_postgame_players[row].standing_text);
	}
	if (team)
	{
		team->widget_get_text_buffer()->set_text(g_postgame_players[row].team_name);
	}
	if (score1_text && score2_text)
	{
		s_string_buffer format;
		word score1[0x100];
		word score2[0x100];
		long value1 = 0;
		long value2 = 0;

		format.text[0] = 0;
		score1[0] = 0;
		score2[0] = 0;
		if (g_postgame_statistics_game_type == 2)
		{
			value1 = g_postgame_players[row].primary_mode_statistic;
			value2 = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == 1)
		{
			value1 = g_postgame_players[row].primary_mode_statistic;
			value2 = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == 3)
		{
			value1 = g_postgame_players[row].primary_mode_statistic;
			value2 = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == 4)
		{
			value1 = g_postgame_players[row].primary_mode_statistic;
			value2 = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == 7)
		{
			value1 = g_postgame_players[row].primary_mode_statistic;
			value2 = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == 8)
		{
			value1 = g_postgame_players[row].primary_mode_statistic;
			value2 = g_postgame_players[row].secondary_mode_statistic;
		}
		else if (g_postgame_statistics_game_type == 9)
		{
			value1 = g_postgame_players[row].primary_mode_statistic;
			value2 = g_postgame_players[row].secondary_mode_statistic;
		}
		if (g_postgame_statistics_game_type == 2)
		{
			format.load((c_widget *)get_screen(), 0xb000736);
			unicode_string_format(score1, format.text, value1 / 60, value1 % 60);
		}
		else
		{
			unicode_string_format(score1, (const word *)L"%d", value1);
		}
		unicode_string_format(score2, (const word *)L"%d", value2);
		score1_text->widget_get_text_buffer()->set_text(score1);
		score2_text->widget_get_text_buffer()->set_text(score2);
	}
}

/* the player's name and four counts */
// @retail 0x234527
void c_postgame_combat_totals_list::fill_row(c_ui_widget *item, long row)
{
	word text[0x100];
	c_ui_widget *header;
	c_ui_widget *name;
	c_ui_widget *text1;
	c_ui_widget *text2;
	c_ui_widget *text3;
	c_ui_widget *text4;

	text[0] = 0;
	header = item->find_child(10, 0, false);
	name = header->find_child(6, 0, false);
	text1 = header->find_child(6, 1, false);
	text2 = header->find_child(6, 2, false);
	text3 = header->find_child(6, 3, false);
	text4 = header->find_child(6, 4, false);
	show_row(row, item);
	if (name)
	{
		name->widget_get_text_buffer()->set_text(g_postgame_players[row].name);
	}
	if (text1)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].kills);
		text1->widget_get_text_buffer()->set_text(text);
	}
	if (text2)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].assisted_kills);
		text2->widget_get_text_buffer()->set_text(text);
	}
	if (text3)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].times_killed);
		text3->widget_get_text_buffer()->set_text(text);
	}
	if (text4)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].self_kills);
		text4->widget_get_text_buffer()->set_text(text);
	}
}

/* the kills between the player of the row and the focused player */
// @retail 0x2346d9
void c_postgame_versus_list::fill_row(c_ui_widget *item, long row)
{
	word text[0x100];
	c_ui_widget *header;
	c_ui_widget *name;
	c_ui_widget *killed;
	c_ui_widget *killed_by;
	long column;

	text[0] = 0;
	header = item->find_child(10, 0, false);
	name = header->find_child(6, 0, false);
	killed = header->find_child(6, 1, false);
	killed_by = header->find_child(6, 2, false);
	if (get_focused_datum() != NONE)
	{
		column = get_focused_datum() & 0xffff;
	}
	else
	{
		column = 0;
	}
	show_row(row, item);
	if (name)
	{
		name->widget_get_text_buffer()->set_text(g_postgame_players[row].name);
	}
	if (killed)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[column].values[row]);
		killed->widget_get_text_buffer()->set_text(text);
	}
	if (killed_by)
	{
		unicode_string_format(text, (const word *)L"%d", g_postgame_players[row].values[column]);
		killed_by->widget_get_text_buffer()->set_text(text);
	}
}

/* the player's name, medal count and up to eight of the medals' names */
// @retail 0x23482c
void c_postgame_medals_list::fill_row(c_ui_widget *item, long row)
{
	c_ui_widget *header = item->find_child(10, 0, false);
	c_ui_widget *name = header->find_child(6, 0, false);
	c_ui_widget *count_text = header->find_child(6, 1, false);
	c_ui_widget *medals_text = header->find_child(6, 2, false);
	word text[0x100];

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
			long i;

			medal_name.text[0] = 0;
			text[0] = 0;
			shown = 0;
			long string_ids[0x18] =
			{
				0xf000741, 0xf000742, 0xf000743, 0xf000744, 0xf000745, 0xf000746,
				0xb000747, 0xe000748, 0x9000749, 0xc00074a, 0xe00074b, 0xf00074c,
				0xb00074d, 0x1000074e, 0x1100074f, 0x11000750, 0x11000751, 0x11000752,
				0x9000753, 0x11000754, 0xb000755, 0xa000756, 0x11000757, 0xd000758
			};
			for (i = 0x17; i >= 0 && shown < 8; i--)
			{
				if (g_postgame_players[row].medals & (1 << i))
				{
					if (shown)
					{
						unicode_string_append(text, (const word *)L" ", 0x100);
						text[0xff] = 0;
					}
					medal_name.load((c_widget *)get_screen(), string_ids[i]);
					unicode_string_append(text, medal_name.text, 0x100);
					shown++;
					text[0xff] = 0;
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

/* the row's name, kills, deaths, accuracy and assists */
// @retail 0x234a97
void c_postgame_accuracy_list::fill_row(c_ui_widget *item, long row)
{
	s_string_buffer text;
	word percent_text[256];

	text.text[0] = 0;
	c_ui_widget *header = item->find_child(10, 0, false);
	c_ui_widget *name = header->find_child(6, 0, false);
	c_ui_widget *score = header->find_child(6, 1, false);
	c_ui_widget *total = header->find_child(6, 2, false);
	c_ui_widget *percent = header->find_child(6, 3, false);
	c_ui_widget *extra = header->find_child(6, 4, false);
	show_row(row, item);
	if (name)
	{
		name->widget_get_text_buffer()->set_text(g_postgame_players[row].name);
	}
	if (score)
	{
		unicode_string_format(text.text, (const word *)L"%d", g_postgame_players[row].value);
		score->widget_get_text_buffer()->set_text(text.text);
	}
	if (total)
	{
		unicode_string_format(text.text, (const word *)L"%d", g_postgame_players[row].count);
		total->widget_get_text_buffer()->set_text(text.text);
	}
	if (percent)
	{
		long percentage;

		percent_text[0] = 0;
		percentage = 0;
		if (g_postgame_players[row].count > 0)
		{
			percentage = (long)((real)g_postgame_players[row].value * 100.0f / (real)g_postgame_players[row].count);
		}
		text.load((c_widget *)get_screen(), 0x11000759);
		unicode_string_format(percent_text, text.text, percentage);
		percent->widget_get_text_buffer()->set_text(percent_text);
	}
	if (extra)
	{
		unicode_string_format(text.text, (const word *)L"%d", g_postgame_players[row].head_hits);
		extra->widget_get_text_buffer()->set_text(text.text);
	}
}

/* ---- the tabs ---- */

// Sets the title and the place and score headings above the team standings.
// @retail 0x2337e9
c_postgame_team_standings_tab::c_postgame_team_standings_tab(long screen_id, long a, long b, word user_flags) :
	c_ui_screen(screen_id, a, b, user_flags),
	list(user_flags)
{
}

// Sets the player score headings and chooses two additional columns for the game type.
// @retail 0x233892
c_postgame_player_scores_tab::c_postgame_player_scores_tab(long screen_id, long a, long b, word user_flags) :
	c_ui_screen(screen_id, a, b, user_flags),
	list(screen_id == 0xb9, user_flags)
{
}

// Sets the title and headings for kills, assists, deaths and suicides.
// @retail 0x233a41
c_postgame_combat_totals_tab::c_postgame_combat_totals_tab(long screen_id, long a, long b, word user_flags) :
	c_ui_screen(screen_id, a, b, user_flags),
	list(screen_id == 0xb9, user_flags)
{
}

// Labels the columns for kills by and against the selected player.
// @retail 0x233b44
c_postgame_versus_tab::c_postgame_versus_tab(long screen_id, long a, long b, word user_flags) :
	c_ui_screen(screen_id, a, b, user_flags),
	list(screen_id == 0xb9, user_flags)
{
}

// Sets the title and headings for the medal totals and names.
// @retail 0x233bf8
c_postgame_medals_tab::c_postgame_medals_tab(long screen_id, long a, long b, word user_flags) :
	c_ui_screen(screen_id, a, b, user_flags),
	list(screen_id == 0xb9, user_flags)
{
}

// Labels the columns for hits, shots fired, accuracy and headshots.
// @retail 0x233cac
c_postgame_accuracy_tab::c_postgame_accuracy_tab(long screen_id, long a, long b, word user_flags) :
	c_ui_screen(screen_id, a, b, user_flags),
	list(screen_id == 0xb9, user_flags)
{
}

// @retail 0x2332a7 destructor c_postgame_team_standings_tab
// @retail 0x233ce9 deleting c_postgame_team_standings_tab

// @retail 0x232d43
bool c_postgame_team_standings_tab::v10(s_widget_event *event)
{
	return c_ui_widget::v10(event);
}

bool c_postgame_player_scores_tab::v10(s_widget_event *event)
{
	return c_ui_widget::v10(event);
}

bool c_postgame_combat_totals_tab::v10(s_widget_event *event)
{
	return c_ui_widget::v10(event);
}

bool c_postgame_versus_tab::v10(s_widget_event *event)
{
	return c_ui_widget::v10(event);
}

bool c_postgame_medals_tab::v10(s_widget_event *event)
{
	return c_ui_widget::v10(event);
}

bool c_postgame_accuracy_tab::v10(s_widget_event *event)
{
	return c_ui_widget::v10(event);
}

/* the item of the row the list shows (the list's slot 20): filled, and its
   player's voice icon shown */
// @retail 0x233ea9
void c_postgame_statistics_list::v20(c_ui_widget *item, long unused)
{
	c_ui_screen *tab = (c_ui_screen *)parent;
	c_postgame_statistics_screen *screen = (c_postgame_statistics_screen *)parent->parent->parent;

	{
		if (tab != 0 && tab == screen->tab_bar.focused)
		{
			long row = widget_item(item)->datum_index & 0xffff;

			if (row >= 0 && row < count)
			{
				fill_row(item, row);
				if (!row_kind)
				{
					if (screen->is_saved_film)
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

/* ---- the screen ---- */

/* a random value in [lower, upper) from the second seed */
__forceinline short postgame_random_range(short lower, short upper)
{
	dword *seed = &g_random_seeds->seed;
	*seed = *seed * 0x19660d + 0x3c6ef35f;
	return lower + (short)(((upper - lower) * (*seed >> 16)) >> 16);
}

// @retail 0x2331a2
c_postgame_statistics_screen::c_postgame_statistics_screen(long screen_id, long a, long b, word user_flags) :
	c_ui_screen(screen_id, a, b, user_flags),
	tab_bar(user_flags),
	tab1(screen_id, a, b, user_flags),
	tab2(screen_id, a, b, user_flags),
	tab3(screen_id, a, b, user_flags),
	tab4(screen_id, a, b, user_flags),
	tab5(screen_id, a, b, user_flags),
	tab6(screen_id, a, b, user_flags),
	is_saved_film(false),
	start_time(0),
	value5ef8(postgame_random_range(0, 15000))
{
	is_saved_film = screen_id == 0xb9;
}

// Creates the postgame statistics screen for the finished match and attaches it to the requested window.
// @retail 0x2332bc destructor c_postgame_statistics_screen
// @retail 0x233289 deleting c_postgame_statistics_screen

// Creates the postgame statistics screen for the finished match and attaches it to the requested window.
// @retail 0x23334f
c_ui_screen *__stdcall postgame_create_match_report(s_screen_parameters *parameters)
{
	c_postgame_statistics_screen *screen = new c_postgame_statistics_screen(0x10, parameters->a, parameters->b, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// Creates the saved film version of the statistics screen with player cards and voice icons disabled.
// @retail 0x233395
c_ui_screen *__stdcall postgame_film_statistics_screen_load(s_screen_parameters *parameters)
{
	c_postgame_statistics_screen *screen = new c_postgame_statistics_screen(0xb9, parameters->a, parameters->b, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

/* the screen's create function */
// @retail 0x232d4e
screen_load_proc c_postgame_statistics_screen::get_load_proc()
{
	return postgame_create_match_report;
}

// @retail 0x2333dd
void c_postgame_statistics_screen::v17()
{
	c_ui_screen *tab;

	tab = &tab1;
	tab->v17();
	tab = &tab2;
	tab->v17();
	tab = &tab3;
	tab->v17();
	tab = &tab4;
	tab->v17();
	tab = &tab5;
	tab->v17();
	tab = &tab6;
	tab->v17();
}

/* the tabs and their lists; the first tab shows unless it has no rows */
// @retail 0x233423
void c_postgame_statistics_screen::v18(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		&tab_bar,
		6,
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
	c_ui_widget::v1();
	tab = &tab1;
	tab->v18(0);
	tab = &tab2;
	tab->v18(0);
	tab = &tab3;
	tab->v18(0);
	tab = &tab4;
	tab->v18(0);
	tab = &tab5;
	tab->v18(0);
	tab = &tab6;
	tab->v18(0);
	start_time = network_clock_now();
	if (tab1.parent)
	{
		if (g_postgame_team_count > 0)
		{
			tab = &tab1;
			tab->v7(&tab1.list);
			tab_bar.focused = tab;
		}
		else
		{
			tab = &tab2;
			tab->v7(&tab2.list);
			tab_bar.focused = tab;
			tab1.is_visible = false;
		}
	}
	else
	{
		start_animation(3);
	}
}

/* the subtitle tells how to leave and whether a player's card can be shown */
// @retail 0x2335b7
void c_postgame_statistics_screen::v3()
{
	if (tab_bar.focused)
	{
		bool can_leave = !network_session_manager_is_leader() && !is_saved_film;
		long index = 0;
		c_ui_widget *text = 0;
		long string_ids[4] = { 0x1d000764, 0x16000763, 0xd000766, 0x6000765 };

		if (tab_is_current(&tab1))
		{
			index = can_leave ? 2 : 3;
			text = tab1.find_child(6, 4, false);
		}
		else if (tab_is_current(&tab2))
		{
			index = !can_leave;
			text = tab2.find_child(6, 6, false);
		}
		else if (tab_is_current(&tab3))
		{
			index = !can_leave;
			text = tab3.find_child(6, 6, false);
		}
		else if (tab_is_current(&tab4))
		{
			index = !can_leave;
			text = tab4.find_child(6, 4, false);
		}
		else if (tab_is_current(&tab5))
		{
			index = !can_leave;
			text = tab5.find_child(6, 4, false);
		}
		else if (tab_is_current(&tab6))
		{
			index = !can_leave;
			text = tab6.find_child(6, 6, false);
		}
		if (!online_is_logged_on() || session_lobby_is_campaign() || session_lobby_is_offline())
		{
			if (index < 2)
			{
				index += 2;
			}
		}
		subtitle.widget_text_set_from_screen(string_ids[index]);
		if (text)
		{
			text->is_visible = g_postgame_player_count <= 0;
		}
	}
	c_ui_widget::v3();
}

/* the dialog's choice leaves the game */
// @retail 0x233786
bool __stdcall postgame_on_leave_confirmed(long controller_index)
{
	session_lobby_leave_both(false);
	return true;
}

/* B or back: the saved film's statistics close, a host's are left by the
   dialog */
// @retail 0x233792
bool c_postgame_statistics_screen::handle_back(s_widget_event *event)
{
	bool result = false;
	bool leaving = network_session_manager_is_leader();

	switch (event->param)
	{
	case 1:
	case 13:
		if (is_saved_film)
		{
			start_animation(3);
		}
		else if (leaving)
		{
			session_party_return_to_lobby();
		}
		else
		{
			dialog_choice_show(3, 0x98, 4, 1 << event->controller_index, postgame_on_leave_confirmed, 0, 0);
		}
		result = true;
		break;
	}
	return result;
}

// @retail 0x2336ef
bool c_postgame_statistics_screen::v10(s_widget_event *event)
{
	if (event->type == 5)
	{
		handle_back(event);
	}
	return c_ui_screen::v10(event);
}

/* the screen fades in over the game's last view two seconds after it opens */
// @retail 0x23370e
void c_postgame_statistics_screen::v23(void *window)
{
	if (!is_saved_film)
	{
		long elapsed = network_clock_elapsed(start_time);
		dword color;

		if (elapsed <= 2000)
		{
			color = 0xff000000;
		}
		else
		{
			long fade = elapsed - 2000;

			if (fade < 0)
			{
				fade = 0;
			}
			else if (fade > 2000)
			{
				fade = 2000;
			}
			color = real_to_long((1.0f - (real)fade * 0.0005f) * 255.0f) << 24;
		}
		((c_render_window *)window)->window_fill_background(color);
	}
}
