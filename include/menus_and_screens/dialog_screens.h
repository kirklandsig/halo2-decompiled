/* The dialogs that report an error or ask a question: one with an "ok" button and one with two choices
   (src/menus_and_screens/dialog_screens.cpp). */

#ifndef DIALOG_SCREENS_H
#define DIALOG_SCREENS_H

#include "base_definitions.h"
#include "screen_widgets.h"

/* The IDs of the screens that show the dialogs. The OK dialog always uses its own screen.
   A two-choice dialog has a usual screen and an alternate one. The user interface globals keep the dialogs
   in groups, and either the dialog or its group can select the alternate screen. */
enum
{
	k_choice_dialog_screen_id = 7,
	k_ok_dialog_screen_id = 8,
	k_choice_dialog_other_screen_id = 0xf0
};

/* The dialogs, by the number that finds their texts in the user interface globals. A name tells when the game
   opens the dialog. */
enum e_dialog
{
	/* Leaving or quitting a game. A hopper is a matchmaking playlist.
	   A limited hopper restricts party size. In an open hopper one party can fill the game.
	   For leave_matchmaking_alone, quit_online_game_alone and quit_open_hopper_alone, "alone"
	   includes a party that shares one console. For quit_limited_hopper_alone and quit_network_game_alone,
	   the party must have just one player. */
	_dialog_quit_one_of_several_accounts = 0x07,
	_dialog_leave_game_to_join = 0x09,
	_dialog_quit_network_game_as_member = 0x37,
	_dialog_leave_lobby = 0x8b,
	_dialog_leave_matchmaking = 0x8c,
	_dialog_leave_matchmaking_alone = 0x8d,
	_dialog_leave_match_results = 0x98,
	_dialog_quit_network_game_as_leader = 0xa1,
	_dialog_quit_campaign = 0xa8,
	_dialog_restart_level = 0xaa,
	_dialog_end_game = 0xaf,
	_dialog_quit_network_game_alone = 0xb0,
	_dialog_quit_limited_hopper_as_leader = 0xb1,
	_dialog_quit_limited_hopper_as_member = 0xb2,
	_dialog_quit_online_game_as_leader = 0xb3,
	_dialog_quit_online_game_alone = 0xb4,
	_dialog_quit_online_game_as_member = 0xb5,
	_dialog_quit_campaign_of_several = 0xb7,
	_dialog_connection_lost_in_campaign = 0xb8,
	_dialog_quit_as_guest = 0xba,
	_dialog_quit_limited_hopper_alone = 0xbb,
	_dialog_quit_open_hopper_alone = 0xbc,
	_dialog_quit_open_hopper_as_leader = 0xbd,
	_dialog_quit_open_hopper_as_member = 0xbe,

	/* saved games, profiles and variants */
	_dialog_delete_variant = 0x0b,
	_dialog_profile_not_saved = 0x0c,
	_dialog_variant_not_saved = 0x0d,
	_dialog_no_space_to_play = 0x20,
	_dialog_too_many_profiles = 0x4a,
	_dialog_too_many_variants = 0x4b,
	_dialog_no_space_for_profile = 0x4e,
	_dialog_no_space_for_variant = 0x4f,
	_dialog_profile_is_builtin = 0x53,
	_dialog_profile_is_in_use = 0x57,
	_dialog_delete_profile = 0x70,
	_dialog_unreadable_profile = 0x77,
	_dialog_unreadable_variant = 0x79,
	_dialog_unreadable_playlist = 0x7b,
	_dialog_no_space_for_campaign = 0x80,
	_dialog_unreadable_campaign = 0x81,

	/* Virtual keyboard errors, by the entry types of e_virtual_keyboard_type in screen_text_entry.h.
	   Nothing opens the two unused pairs of names, so what they name is unknown. */
	_dialog_profile_name_taken = 0x46,
	_dialog_variant_name_taken = 0x47,
	_dialog_unused_first_name_pair_taken = 0x48,
	_dialog_unused_second_name_pair_taken = 0x49,
	_dialog_bad_profile_name = 0x58,
	_dialog_bad_variant_name = 0x59,
	_dialog_bad_unused_first_name_pair = 0x5a,
	_dialog_bad_unused_second_name_pair = 0x5b,
	_dialog_bad_clan_name = 0x8e,
	_dialog_bad_gamertag = 0xa7,

	/* signing in */
	_dialog_connection_unavailable = 0x23,
	_dialog_online_update_required = 0x24,
	_dialog_online_servers_busy = 0x25,
	_dialog_signed_in_elsewhere = 0x26,
	_dialog_account_needs_attention = 0x27,
	_dialog_account_message_waiting = 0x28,
	_dialog_sign_out = 0x30,
	_dialog_online_play_required = 0x32,
	_dialog_online_play_needs_network = 0x33,
	_dialog_create_account = 0x35,
	_dialog_online_connection_lost = 0x38,
	_dialog_system_link_unavailable = 0x3b,
	_dialog_wrong_passcode = 0x3c,
	_dialog_leave_online_service = 0x78,
	_dialog_invite_needs_online_play = 0x7c,
	_dialog_join_accepted_invite = 0x7d,
	_dialog_nobody_signed_in = 0x7e,
	_dialog_guests_still_signed_in = 0x88,
	_dialog_invalid_online_account = 0x9a,

	/* losing the link during a system link multiplayer game */
	_dialog_network_session_lost = 0x3a,

	/* joining a game (c_session_join_status_screen::update_tree) */
	_dialog_join_cancelled = 0x3d,
	_dialog_join_host_not_found = 0x3e,
	_dialog_join_host_unreachable = 0x3f,
	_dialog_join_bad_reply = 0x40,
	_dialog_join_game_full = 0x41,
	_dialog_join_not_allowed = 0x42,
	_dialog_join_other_version = 0x43,
	_dialog_join_failed = 0x44,
	_dialog_join_host_busy = 0x45,

	/* other players: friends, the clan and the squad */
	_dialog_remove_clan_member = 0x2f,
	_dialog_remove_friend = 0x74,
	_dialog_transfer_clan_leadership = 0x75,
	_dialog_leave_clan = 0x7a,
	_dialog_friend_plays_other_title = 0x7f,
	_dialog_squad_is_closed = 0x83,
	_dialog_no_online_squad = 0x84,
	_dialog_message_not_sent = 0x39,
	_dialog_squad_is_full = 0x85,
	_dialog_squad_is_in_match = 0x86,
	_dialog_last_clan_leader = 0x96,
	_dialog_boot_player = 0x97,
	_dialog_block_sender = 0xa4,
	_dialog_send_complaint = 0xa5,
	_dialog_change_clan_rank = 0xa6,
	_dialog_no_clan_or_member = 0x5c,
	_dialog_not_shown_after_send = 0x90,  /* The send callback suppresses this service error dialog. */
	_dialog_clan_rank_too_low = 0x5d,

	/* a controller that a player needs is not plugged in (controller_reconnect_dialog_update) */
	_dialog_reconnect_controller_1 = 0x1c,
	_dialog_reconnect_controller_2 = 0x1d,
	_dialog_reconnect_controller_3 = 0x1e,
	_dialog_reconnect_controller_4 = 0x1f,

	/* the rest */
	_dialog_campaign_load_failed = 0x22,
	_dialog_content_search_failed = 0x2c,
	_dialog_open_download_page = 0xa3,
	_dialog_matchmaking_failed = 0xab,
	_dialog_matchmaking_map_copy_failed = 0xac,
	_dialog_matchmaking_cancelled = 0xad,
	_dialog_matchmaking_party_changed = 0xae
};

/* What a dialog shows: its string IDs, the choice that gets focus first and the screen for two choices.
   ui_definition_get_dialog fills it in from the user interface globals. */
struct s_dialog_definition
{
	long dialog_id;
	byte unknown04[2];
	char default_choice;  /* 0 leaves focus alone, 1 selects the first choice, 2 the second. */
	byte unknown07;
	long string_list_index;  /* NONE uses the screen's own strings. */
	long title;
	long message;
	long first_choice;
	long second_choice;
	short screen_id;
	byte unknown1e[2];
};

/* Returns true to request that the dialog close. The screen starts the closing
   animation only if it has not already started.
   The dialog calls this with the screen and its dialog ID on every update,
   even during the closing animation. */
typedef bool (__stdcall *dialog_update_callback)(c_ui_screen *screen, long dialog_id);

/* Returns true to close the dialog or false to leave it open.
   The dialog passes the controller index of the player who makes the choice. */
typedef bool (__stdcall *dialog_choice_callback)(long controller_index);

/* The base of the OK screen and the two-choice screen in src/menus_and_screens/dialog_screens.cpp.
   Each screen keeps its own copies of the localized text and calls an optional update callback. */
class c_dialog_screen : public c_ui_screen
{
public:
	c_dialog_screen(long screen_id, long channel, long window_slot, word user_flags);

	/* Refreshes the title and message and checks whether to start closing. */
	virtual void update_tree();

	/* Makes B, Y and Back do nothing. Returns true for them, so B and Back do not ask the window to go back,
	   and false for any other event.
	   The two-choice dialog intercepts B and Back first to select choice two. */
	virtual bool on_event(s_widget_event *event);

	/* Initializes the widget tree. Each derived screen sets up its own button or list. */
	virtual void load(void *parameters) { c_ui_widget::initialize(); }
	virtual screen_load_proc get_load_proc() = 0;

	/* Loads the title, message, choice labels and default choice for the requested dialog.
	   Keeps the requested ID even if the text comes from the fallback dialog. */
	void set_dialog(long dialog_id, bool unused);

	long dialog_id;
	word title[k_ui_text_capacity];
	word message[k_ui_text_capacity];
	word first_choice[k_ui_text_capacity];
	word second_choice[k_ui_text_capacity];
	char default_choice;
	byte unknowne15[3];
	dialog_update_callback on_update;
};

/* Opens the "ok" dialog with the texts of an e_dialog. user_flags has a bit for each controller that can answer.
   channel is an e_window_channel. window_slot selects a controller's window or k_window_channel_shared_window.
   Both are explained in screen_widgets.h.
   Without a choice callback, pressing OK closes the dialog. */
void dialog_ok_show(long channel, long dialog_id, long window_slot, short user_flags,
	dialog_choice_callback chosen, dialog_update_callback on_update);

/* Opens the two-choice dialog. Empty choice labels fall back to OK and Cancel respectively.
   Either choice closes the dialog unless its callback returns false. */
void dialog_choice_show(long channel, long dialog_id, long window_slot, short user_flags,
	dialog_choice_callback first_chosen, dialog_choice_callback second_chosen, dialog_update_callback on_update);

/* Opens a two-choice dialog with a callback for the first choice only.
   The second choice closes the dialog. */
void dialog_confirm_show(long channel, long window_slot, short user_flags,
	dialog_choice_callback first_chosen, long dialog_id);

/* Fills in the dialog's string IDs, initial focus and screen from the user interface globals.
   The function is in src/menus_and_screens/ui_drawing_and_resources.cpp.
   Uses the first matching dialog and takes missing strings and focus from its group.
   A missing ID falls back to dialog 1. If that too is missing, the result has ID 1,
   the usual choice screen and no string list. */
void ui_definition_get_dialog(s_dialog_definition *definition, long dialog_id);

#endif
