/* The lobby screen shows the party, the selected game and the countdown to play.
   Each local controller can preview a team change before sending it to the party. */

#ifndef SESSION_LOBBY_SCREEN_H
#define SESSION_LOBBY_SCREEN_H

#include "layout_checks.h"
#include "screen_widgets.h"
#include "lobby_text_buffer.h"

/* While the selector is open, valid is true even if the player chooses to play without a team. */
class c_session_lobby_local_team
{
public:
	c_session_lobby_local_team();
	bool valid;
	byte unknown01;
	short team;
};
CHECK_SIZE(c_session_lobby_local_team, 4);

typedef void (c_ui_screen::*session_choice_method)(s_controller_reference **controller, long *item);

/* Both lobby buttons send the controller and the chosen item to the same screen method. */
class c_session_choice_handler : public c_list_item_delegate
{
public:
	c_session_choice_handler(c_ui_screen *owner, session_choice_method method) :
		owner(owner), method(method) {}
	virtual void invoke(s_controller_reference **controller, long *item);
	c_ui_screen *owner;
	session_choice_method method;
};

/* The lobby reads these fields from the variant returned by network_session_interface_get_game_variant. */
struct s_session_lobby_session_view
{
	byte unknown00[0x44];
	long kind;	/* The screen ignores the variant if the game type is zero. */
	byte flags;	/* Bit 0 enables teams. */
};
CHECK_OFFSET(s_session_lobby_session_view, kind, 0x44);
CHECK_OFFSET(s_session_lobby_session_view, flags, 0x48);

/* The lobby sorts players by the team in each 0x90-byte record from session_party_get_player_properties. */
struct s_session_lobby_player_properties
{
	byte unknown00[0x7c];
	char team;
	byte unknown7d[0x90 - 0x7d];
};
CHECK_SIZE(s_session_lobby_player_properties, 0x90);
CHECK_OFFSET(s_session_lobby_player_properties, team, 0x7c);

/* c_session_lobby_screen::mode, the pane that the lobby shows. */
enum e_lobby_pane
{
	_lobby_pane_custom_game = 0,
	_lobby_pane_campaign,
	_lobby_pane_matchmaking
};

/* Screen 0xe keeps its controls, team choices and text buffers in 0x1474 bytes. */
class c_session_lobby_screen : public c_ui_screen
{
public:
	c_session_lobby_screen(long channel, long window_slot, word user_flags);
	virtual screen_load_proc get_load_proc();
	virtual void load(void *parameters);
	virtual void dispose();
	virtual void update_tree();
	void update_privacy_text();
	void close_settings_screens();
	void set_team_choice_open(long controller, bool open);
	void change_team(long controller, long delta);
	void show_session_state();
	void update_countdown(bool signed_in_needed);
	void reset_teams_on_game_change(byte *variant);
	void update_alone_hint_text();
	void handle_lobby_choice(s_controller_reference **controller, long *item);

	/* Before the countdown, A or Start on a free controller opens sign-in in the lobby
	   if fewer than 16 party slots are occupied. */
	virtual bool handle_event(s_widget_event *event);

	c_menu_push_button button0;
	c_menu_push_button button1;
	bool leader_buttons_enabled;
	bool was_start_button_focused;
	byte was_team_game;
	bool closed_settings_screens;
	c_session_lobby_local_team teams[4];
	s_lobby_text_buffer text[6];
	long countdown_stage;	/* Each new second from three down to zero triggers a sound. */
	dword countdown_time;	/* The lobby records the time in milliseconds when three seconds remain. */
	short mode;		/* an e_lobby_pane */
	bool settings_invalid;	/* The selected game failed validation on entry. */
	c_session_choice_handler choice0;
	c_session_choice_handler choice1;
	bool unused1460;
	long unused1464;
	bool task_active;	/* The screen calls session_search_menu_close on exit if this flag is set. */
	long unused146c;
	dword state_shown_time;	/* The leader clears the shared status after three seconds. */
};
CHECK_SIZE(c_session_lobby_screen, 0x1474);
CHECK_OFFSET(c_session_lobby_screen, teams, 0x814);

inline void c_session_choice_handler::invoke(s_controller_reference **controller, long *item)
{
	(owner->*method)(controller, item);
}

struct s_session_screen_state;

/* An open team selector keeps the Start and Settings buttons from taking focus. */
long __fastcall session_lobby_screen_any_team_valid(s_session_screen_state const *screen);

#endif
