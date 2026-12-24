// @flags /O1 /Gr
/* The lobby builds the player list from the party and shows the game settings and countdown.
   The input handlers in network_session_screens.cpp let each local player choose a team. */

#include "session_lobby_screen.h"
#include "base_definitions.h"
#include <stdlib.h>
#include <string.h>

// @retail 0x24fa12
c_session_lobby_local_team::c_session_lobby_local_team()
{
	team = NONE;
	valid = false;
}

/* This view exposes the four pending team choices to the button update in network_session_screens.cpp. */
struct s_session_screen_state
{
	byte unknown00[0x814];
	c_session_lobby_local_team teams[4];
};

/* An open team selector keeps the Start and Settings buttons from taking focus. */
// @retail 0x24fa23
long session_lobby_screen_any_team_valid(s_session_screen_state const *screen)
{
	return screen->teams[0].valid || screen->teams[1].valid ||
		screen->teams[2].valid || screen->teams[3].valid;
}

c_ui_screen *__stdcall session_lobby_screen_load(s_screen_parameters *parameters);

// @retail 0x24fa1d
screen_load_proc c_session_lobby_screen::get_load_proc()
{
	return session_lobby_screen_load;
}

// @retail 0x24fa4c
c_ui_screen *__stdcall session_lobby_screen_load(s_screen_parameters *parameters)
{
	c_session_lobby_screen *screen = new c_session_lobby_screen(parameters->a, parameters->b, parameters->user_flags);
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x24fa88
c_session_lobby_screen::c_session_lobby_screen(long a, long b, word user_flags) :
	c_ui_screen(0xe, a, b, user_flags),
	button0(0, user_flags),
	button1(1, user_flags),
	leader_buttons_enabled(true),
	was_start_button_focused(true),
	was_team_game(0),
	closed_settings_screens(false),
	countdown_stage(NONE),
	countdown_time(0),
	mode(0),
	settings_invalid(false),
	choice0(this, (session_choice_method)&c_session_lobby_screen::handle_lobby_choice),
	choice1(this, (session_choice_method)&c_session_lobby_screen::handle_lobby_choice),
	value1460(false),
	value1464(0),
	task_active(false),
	value146c(NONE),
	state_shown_time(0)
{
}

// @retail 0x24fba2 destructor c_session_lobby_screen

// @retail 0x24fb86 deleting c_session_lobby_screen

/* The Xbox Live menu sets this flag when the player chooses the last playlist again. */
extern bool g_session_lobby_countdown_requested;
bool session_lobby_is_matchmaking(void);
bool network_session_manager_is_leader(void);
long window_manager_get_game_variant_index(void);
bool session_lobby_can_enter_hopper(long index);
void session_lobby_set_hopper(long value);
long player_slot_find_signed_in(long mode);
bool session_lobby_advance_countdown(long controller, long countdown, long minimum);
void ui_play_sound(long sound);
bool session_lobby_has_valid_game(void);

/* In matchmaking, the leader can reuse the last playlist if the party qualifies.
   A failed attempt to start the three-second countdown plays an error sound.
   In other modes the lobby marks invalid settings for the next update. */
// @retail 0x24fbea
void session_lobby_screen_enter(c_session_lobby_screen *screen)
{
	if (session_lobby_is_matchmaking())
	{
		if (network_session_manager_is_leader() && g_session_lobby_countdown_requested && session_lobby_can_enter_hopper(window_manager_get_game_variant_index()))
		{
			session_lobby_set_hopper(window_manager_get_game_variant_index());
			if (!session_lobby_advance_countdown(player_slot_find_signed_in(0), 3, 3))
				ui_play_sound(2);
		}
	}
	else if (!session_lobby_has_valid_game())
		screen->settings_invalid = true;
}

long session_lobby_get_mode(void);

/* Offline, system link and online games share the same campaign and custom game panes.
   The current pane stays visible until the session has a known lobby mode. */
// @retail 0x24ff0a
void session_lobby_screen_update_pane(c_session_lobby_screen *screen)
{
	short mode = 0;
	switch (session_lobby_get_mode())
	{
	case 0: mode = 1; break;
	case 1: mode = 0; break;
	case 2: mode = 1; break;
	case 3: mode = 0; break;
	case 4: mode = 1; break;
	case 5: mode = 0; break;
	case 6: mode = 2; break;
	default: mode = screen->mode; break;
	}
	if (mode != screen->mode)
	{
		long pane = mode;
		screen->select_pane((short *)&pane);
		screen->mode = mode;
	}
}

struct s_session_player_view;
bool session_lobby_is_starting(void);
long session_lobby_is_team_game(s_session_player_view *player);

/* The leader and other players see different prompts. Until the countdown starts,
   the prompts also depend on whether the game uses teams. */
// @retail 0x24ff61
void session_lobby_screen_update_help_text(c_ui_widget *screen, bool leads_party, s_session_player_view *session)
{
	c_label_widget_base *text = (c_label_widget_base *)screen->find_child(6, 1, false);
	if (text)
	{
		long string_handle;
		if (session_lobby_is_starting())
			string_handle = leads_party ? 0x2700021b : 0x2000021a;
		else
		{
			if (leads_party)
				string_handle = (byte)session_lobby_is_team_game(session) ? 0x25000217 : 0x26000216;
			else
				string_handle = (byte)session_lobby_is_team_game(session) ? 0x1d000219 : 0x1e000218;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

long ui_definition_get_screen_tag(long screen_id);
bool text_string_is_ready(word const *string, long font);
void session_search_menu_close(void);
byte *session_party_get_player_properties(long player_index);

/* Start and Settings both call handle_lobby_choice. Bit 0 in the screen request marks a return
   to the lobby, so the screen skips the entry checks and any automatic countdown. */
// @retail 0x24fc53
void c_session_lobby_screen::v18(void *parameters)
{
	/* The unused definition lookup matches the original's code. */
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	c_ui_widget *buttons[2] = { &button0, &button1 };
	s_screen_layout layout = { 0, 1, { { 2, buttons, 0, 0 } } };
	build(&layout);
	delegate_register(&button0.handlers, &choice0);
	delegate_register(&button1.handlers, &choice1);
	value1464 = 0;
	value146c = NONE;
	task_active = false;
	value1460 = false;
	c_ui_widget::v1();
	v7(&button0);
	if (!(*(byte *)parameters & 1))
		session_lobby_screen_enter(this);
	text_string_is_ready((word const *)L"0123456789", 4);
	g_session_lobby_countdown_requested = false;
}

/* If task_active is set, the lobby closes its search before the child widgets release their resources. */
// @retail 0x24fd21
void c_session_lobby_screen::v2()
{
	if (task_active)
	{
		session_search_menu_close();
		task_active = false;
	}
	c_ui_widget::v2();
}

/* The sort compares party slot indices by their assigned teams, even during a local team change. */
// @retail 0x24fd41
int __cdecl session_lobby_player_compare_team(void const *left, void const *right)
{
	/* Taking the address of the first argument matches the original's code. */
	void const *const *left_slot_ref = &left;
	s_session_lobby_player_properties *left_player = (s_session_lobby_player_properties *)session_party_get_player_properties(*(long const *)*left_slot_ref);
	s_session_lobby_player_properties *right_player = (s_session_lobby_player_properties *)session_party_get_player_properties(*(long const *)right);
	char left_team = left_player->team;
	char right_team = right_player->team;
	return left_team > right_team ? 1 : left_team < right_team ? -1 : 0;
}

long session_lobby_get_status(real *progress);
long session_lobby_status_string(long state);
long network_session_interface_find_player_49b8();
bool session_leader_has_player(long player_index);
bool session_countdown_is_waiting();
bool session_lobby_is_campaign();
byte session_leader_is_in_settings();
long session_lobby_get_maximum_teams();
long network_session_interface_player_limit();
long session_party_player_count();
bool session_state_text_is_pulsing(long state);

/* Status 7 explains the campaign player requirement or the map's team limit. Status 8 tells players
   whether the leader is editing settings. During the countdown (10), the message distinguishes
   a player's delay from a wait for all machines to be ready. */
// @retail 0x24ffc9
void session_lobby_screen_update_status_text(c_session_lobby_screen *screen, bool leads_party)
{
	/* The extra indirection and separate cases for the same label match the original's code. */
	c_session_lobby_screen *const *screen_reference = &screen;
	short text_index;
	switch ((*screen_reference)->mode)
	{
	case 0: text_index = 2; break;
	case 1: text_index = 2; break;
	case 2: text_index = 2; break;
	default: text_index = NONE; break;
	}
	c_label_widget_base *text = (c_label_widget_base *)(*screen_reference)->find_text(text_index);
	if (text)
	{
		long state = session_lobby_get_status(0);
		long string_handle;
		switch (state)
		{
		case 10:
		{
			long player_index = network_session_interface_find_player_49b8();
			if (player_index != NONE)
				string_handle = session_leader_has_player(player_index) ? 0x1200020d : 0x1b00020c;
			else if (session_countdown_is_waiting())
				string_handle = session_lobby_is_campaign() ? 0x1500015d : 0xa000208;
			else
				string_handle = leads_party ? 0x200001f0 : 0x2b00020b;
			break;
		}
		case 8:
			string_handle = session_leader_is_in_settings() ? 0x170001ee : 0x100001ed;
			break;
		case 7:
			if (session_lobby_is_campaign())
				string_handle = 0xe0001ec;
			else
			{
				switch (session_lobby_get_maximum_teams())
				{
				case 2: string_handle = 0xc0001e5; break;
				case 3: string_handle = 0xc0001e6; break;
				case 4: string_handle = 0xc0001e7; break;
				case 5: string_handle = 0xc0001e8; break;
				case 6: string_handle = 0xc0001e9; break;
				case 7: string_handle = 0xc0001ea; break;
				case 8: string_handle = 0xc0001eb; break;
				default: string_handle = 0xc0001e5; break;
				}
			}
			break;
		default:
			string_handle = session_lobby_status_string(state);
			break;
		}
		if (state == 9)
		{
			/* The player limit warning takes precedence over the leader's start prompt. */
			long limit = network_session_interface_player_limit();
			if (session_party_player_count() > limit)
				string_handle = (*screen_reference)->get_definition_value(0, 3);
		}
		text->widget_text_set_from_screen(string_handle);
		c_ui_text_base *text_object = text->widget_get_text_buffer();
		/* Bit 0 makes the status text pulse. */
		if (session_state_text_is_pulsing(state))
			text_object->flags |= 1;
		else
			text_object->flags &= ~1;
	}
}

byte *network_session_interface_get_data_4db0();
word player_slots_signed_in_mask();
long player_slot_iterate_next(long player_index);
bool session_party_has_player(long player_index);
long session_party_find_controller_player(long player_index);
bool session_lobby_repair_custom_game();
void session_lobby_screen_update_leader_buttons(c_session_lobby_screen *screen);
void session_lobby_screen_update_map_image(c_ui_widget *screen);
void session_lobby_screen_update_campaign_info(c_ui_widget *screen);
struct s_game_variant;
struct s_session_flags_view;
void session_lobby_screen_update_variant_info(c_session_lobby_screen *screen, s_game_variant *variant);
void session_lobby_screen_update_player_list(c_session_lobby_screen *screen, long valid, s_session_flags_view *session,
	long *players, long *local_list, long count);
void session_lobby_clear_leader_in_settings();

/* The inline fill of unused slots matches the original's code. */
#pragma intrinsic(memset)

/* Each frame the lobby matches controllers to party slots and refreshes the countdown and active pane.
   Outside campaign play, a team variant groups the player rows by team. */
// @retail 0x24fd74
void c_session_lobby_screen::v3()
{
	long session_state = session_lobby_get_mode();
	s_session_lobby_session_view *session = (s_session_lobby_session_view *)network_session_interface_get_data_4db0();
	bool leads_party = network_session_manager_is_leader();
	bool host_state = session_lobby_is_campaign();
	if (session && !session->kind)
		session = 0;
	if (settings_invalid && session_lobby_repair_custom_game())
		settings_invalid = false;
	/* The controls use the signed-in players' mask. The screen itself also accepts new players. */
	set_user_flags(player_slots_signed_in_mask());
	*(short *)&user_flags = NONE;
	if (!(byte)session_lobby_is_team_game((s_session_player_view *)session))
	{
		for (long controller = 0; controller != NONE; controller = player_slot_iterate_next(controller))
		{
			teams[controller].valid = false;
			teams[controller].team = NONE;
		}
	}
	long controller_players[4];
	for (long controller = 0; controller != NONE; controller = player_slot_iterate_next(controller))
		controller_players[controller] = session_party_find_controller_player(controller);
	long player_count = 0;
	long players[16];
	memset(players, 0xff, sizeof(players));
	for (long player_index = 0; player_index < 16; ++player_index)
	{
		if (session_party_has_player(player_index))
			players[player_count++] = player_index;
	}
	if (!host_state && session && (session->flags & 1))
		qsort(players, player_count, sizeof(long), session_lobby_player_compare_team);
	close_settings_screens();
	update_countdown(leads_party);
	if (session_state != NONE)
	{
		session_lobby_screen_update_pane(this);
		session_lobby_screen_update_leader_buttons(this);
		session_lobby_screen_update_help_text(this, leads_party, (s_session_player_view *)session);
		session_lobby_screen_update_status_text(this, leads_party);
		update_privacy_text();
		if (host_state)
			session_lobby_screen_update_campaign_info(this);
		else
			session_lobby_screen_update_variant_info(this, (s_game_variant *)session);
		session_lobby_screen_update_map_image(this);
		update_alone_hint_text();
		session_lobby_screen_update_player_list(this, session_state, (s_session_flags_view *)session, players, controller_players, player_count);
		session_lobby_clear_leader_in_settings();
		show_session_state();
	}
	reset_teams_on_game_change((byte *)session);
	c_ui_widget::v3();
}
