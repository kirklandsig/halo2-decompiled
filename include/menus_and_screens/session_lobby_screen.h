/* The lobby screen shows the party, the selected game and the countdown to play.
   Each local controller can preview a team change before sending it to the party. */

#ifndef SESSION_LOBBY_SCREEN_H
#define SESSION_LOBBY_SCREEN_H

#include "input_gamepads.h"
#include "layout_checks.h"
#include "screen_widgets.h"
#include "lobby_text_buffer.h"

struct s_game_variant;

/* c_session_lobby_screen::current_pane selects the layout on screen. The seven session modes
   in e_lobby_mode share these three layouts. */
enum e_lobby_pane
{
	_lobby_pane_custom_game = 0,
	_lobby_pane_campaign,
	_lobby_pane_matchmaking
};

/* The labels and the images of the lobby. The campaign's pane has fewer labels than the other two. */
enum
{
	_lobby_label_help = 1,
	_lobby_label_status = 2,
	_lobby_label_game_type = 3,
	_lobby_label_variant = 4,
	k_first_lobby_setting_label = 6,
	k_lobby_setting_count = 5,
	k_lobby_text_buffer_count = 6,
	_lobby_label_privacy = 12,
	_lobby_label_privacy_in_campaign = 7,
	_lobby_label_wait_for_leader = 45,
	_lobby_label_wait_for_leader_in_campaign = 40,
	_lobby_label_last_results = 47,
	_lobby_label_last_results_in_campaign = 42,
	_lobby_label_alone_in_custom_game = 48,
	_lobby_label_alone_in_campaign = 43,
	_lobby_label_alone_in_matchmaking = 49,

	_lobby_image_map = 2,
	_lobby_image_game = 4
};

/* Texts that the definitions of the lobby and of the matchmaking screen have in their first block. */
enum
{
	k_screen_text_block = 0,
	_screen_text_setting_separator = 0,    /* between the name of a setting and its value */
	_screen_text_too_many_players = 3
};

/* The team selector of one controller. It previews a team before the choice goes to the party. */
class c_session_lobby_local_team
{
public:
	c_session_lobby_local_team();
	bool is_selector_open;
	byte unknown01;
	short team; /* An open selector can hold NONE, the choice to play without a team. */
};
CHECK_SIZE(c_session_lobby_local_team, 4);

typedef void (c_ui_screen::*session_choice_method)(s_widget_event_header **controller, long *button_index);

/* Both lobby buttons send the controller and the button index to the same screen method.
   The button passes the address of its short index through a long pointer.
   The method reads the low 16 bits to distinguish Start from Settings. */
class c_session_choice_handler : public c_list_item_delegate
{
public:
	c_session_choice_handler(c_ui_screen *owner, session_choice_method method) :
		owner(owner), method(method) {}
	virtual void invoke(s_widget_event_header **controller, long *button_index);

	c_ui_screen *owner;
	session_choice_method method;
};

/* The shared lobby screen keeps a team preview for each controller and a single countdown for the party. */
class c_session_lobby_screen : public c_ui_screen
{
public:
	c_session_lobby_screen(long channel, long window_slot, word user_flags);
	virtual screen_load_proc get_load_proc();

	/* Build the screen and give Start the focus. A return to the lobby skips the settings check and automatic
	   countdown of the first visit. */
	virtual void load(void *parameters);
	virtual void dispose();
	virtual void update_tree();

	/* Show who may join the party. Offline games hide the label. */
	void update_privacy_text();

	/* Close profile, account and passcode screens as the game starts. */
	void close_settings_screens();

	/* Open or close a controller's team selector. In a custom game with teams, opening copies the player's current
	   team and closing sends the choice to the party. Cancelling discards the choice without calling this method. */
	void set_team_choice_open(long controller, bool open);

	/* Step an open selector forward or back, wrapping at the map limit and including NONE when allowed. */
	void change_team(long controller, long delta);

	/* Show once why the matchmaking search ended. If the player confirmed leaving, only the cancellation dialog
	   is left out. The leader clears the status after three seconds even then. */
	void show_matchmaking_status();

	/* Follow the countdown and sound each second from three through zero. If the game cannot start, the machine leading
	   the party tries to stop the countdown through its first controller in the session. */
	void update_countdown(bool leads_party);

	/* Close the selectors and fit saved teams to the new team count when local team selection becomes
	   available or unavailable. Only custom games with teams allow local team selection.
	   A change of limit alone leaves the selectors alone. */
	void reset_teams_on_game_change(s_game_variant *variant);

	/* Show the privacy hint for an online party on one machine. */
	void update_alone_hint_text();

	/* Start the countdown or open Settings for the leader. Opening Settings requests a stop to the countdown. */
	void handle_lobby_choice(s_widget_event_header **controller, long *button_index);

	/* Handle lobby input and return true if the lobby or its base screen consumes the event.
	   The lobby consumes events while a dialog is open or the party is absent.
	   X confirms an open team choice. Otherwise it tries to stop or delay a running countdown before
	   opening the selector. If the request succeeds, the press ends there. Left and Right change an open choice.
	   B or Back cancels a team choice first. Otherwise it lets the leader stop the countdown or handles leaving.
	   A or Start confirms a choice or asks to shorten a running countdown. White shows the last results.
	   The base screen still gets the event after a request to shorten the countdown or show results.
	   A or Start on a free controller requests sign-in if the session is in the lobby, the party has a free
	   slot, the lobby status is not counting down and the game is neither starting nor in progress.
	   If online play is required and the network has not started, a network error appears instead. */
	virtual bool on_event(s_widget_event *event);

	c_menu_push_button start_button;
	c_menu_push_button settings_button;
	bool leader_buttons_enabled;
	bool was_start_button_focused;
	byte was_team_game;
	bool closed_settings_screens;
	c_session_lobby_local_team teams[k_maximum_gamepads];
	s_lobby_text_buffer text[k_lobby_text_buffer_count]; /* The lobby uses the first five for variant settings. */
	long countdown_seconds;	/* Seconds left, or NONE when idle. */
	dword three_seconds_left_time;	/* Window time in milliseconds when three seconds remained. Nothing reads it. */
	short current_pane;		/* an e_lobby_pane */
	bool settings_invalid;	/* The selected game failed validation on entry. */
	c_session_choice_handler start_handler;
	c_session_choice_handler settings_handler;
	bool unused1460;
	long unused1464;
	bool is_session_search_open;	/* If set, the screen closes the search for sessions on exit. Nothing sets it. */
	long unused146c;
	dword status_shown_time;	/* Window time in milliseconds, zero until a status is handled. */
};
CHECK_SIZE(c_session_lobby_screen, 0x1474);
CHECK_OFFSET(c_session_lobby_screen, teams, 0x814);

inline void c_session_choice_handler::invoke(s_widget_event_header **controller, long *button_index)
{
	(owner->*method)(controller, button_index);
}

/* Returns 1 if any controller has a team selector open, which prevents the buttons from taking focus. */
long __fastcall session_lobby_screen_is_any_team_selector_open(c_session_lobby_screen const *screen);

#endif
