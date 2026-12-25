/* The settings menus: their rows, the values that a row sets, and the texts that several menus share. The menus are
   in settings_and_options_screens.cpp and their lists partly in profile_and_variant_screens.cpp. The text of a
   handle is in the string list of the screen that shows it. */

#ifndef SETTINGS_MENU_ROWS_H
#define SETTINGS_MENU_ROWS_H

/* The controller settings, in the profile editor and in the pause menu. */
enum e_controller_setting
{
	_controller_setting_thumbsticks = 0,
	_controller_setting_buttons,
	_controller_setting_look_sensitivity,
	_controller_setting_invert_look,
	_controller_setting_auto_level,
	_controller_setting_vibration,
	k_controller_setting_count
};

/* s_player_profile_settings::button_layout. The name tells what differs from the default (player_slot_state.cpp). */
enum e_button_layout
{
	_button_layout_default = 0,
	_button_layout_swapped_triggers,
	_button_layout_melee_on_left_trigger,
	_button_layout_melee_on_right_stick
};

/* The rows of the online visibility. */
enum
{
	_visibility_row_offline = 0,
	_visibility_row_online
};

enum
{
	k_lowest_look_sensitivity = 1,
	k_highest_look_sensitivity = 10
};

/* The rows of a setting with two values. The first row turns it on. */
enum
{
	_setting_row_on = 0,
	_setting_row_off = 1
};

/* s_player_profile_settings::subtitles. By default a cutscene has them where the map's language is not the
   game's. */
enum e_subtitle_setting
{
	_subtitle_setting_default = 0,
	_subtitle_setting_on,
	_subtitle_setting_off
};

/* s_player_profile_settings::voice_through_tv, where the voices of the others are heard. */
enum e_voice_output
{
	_voice_output_automatic = 0,
	_voice_output_speakers,
	_voice_output_headset,
	_voice_output_off
};

/* s_player_profile_settings::voice_mask */
enum e_voice_disguise
{
	_voice_mask_none = 0,
	_voice_mask_anonymous
};

enum
{
	_text_setting_on = 0x2000181,
	_text_setting_off = 0x3000182,
	_text_look_setting_on = 0x6000308,
	_text_look_setting_off = 0x7000309,

	/* the layouts of the sticks and of the buttons; the default ones have the text _string_id_default */
	_text_stick_layout_swapped = 0x80002f5,
	_text_stick_layout_look_sideways_on_left = 0x60002f6,
	_text_stick_layout_look_sideways_on_right = 0xf0002f7,
	_text_button_layout_swapped_triggers = 0x90003e4,
	_text_button_layout_melee_on_left_trigger = 0x50003e5,
	_text_button_layout_melee_on_right_stick = 0xb0003e6,

	_text_look_sensitivity_1 = 0x120003cf,
	_text_look_sensitivity_2 = 0x120003d0,
	_text_look_sensitivity_3 = 0x120003d1,
	_text_look_sensitivity_4 = 0x120003d2,
	_text_look_sensitivity_5 = 0x120003d3,
	_text_look_sensitivity_6 = 0x120003d4,
	_text_look_sensitivity_7 = 0x120003d5,
	_text_look_sensitivity_8 = 0x120003d6,
	_text_look_sensitivity_9 = 0x120003d7,
	_text_look_sensitivity_10 = 0x130003d8,

	_text_voice_mask_anonymous = 0x9000303,
	_text_voice_output_automatic = 0xd000304,
	_text_voice_output_speakers = 0x25000305,
	_text_voice_output_headset = 0x21000306,
	_text_voice_output_off = 0xe000307,

	_text_thumbstick_settings = 0x130003dd,
	_text_button_settings = 0xf0003de,
	_text_look_sensitivity = 0x100003df,
	_text_invert_look = 0xb0003e0,
	_text_auto_level = 0xb0003e1,
	_text_vibration = 0x90003e2,

	/* the difficulties, for the level that a profile has reached and in the choice of a level */
	_text_difficulty_easy = 0x400028e,
	_text_difficulty_normal = 0x60000b8,
	_text_difficulty_heroic = 0x600028f,
	_text_difficulty_legendary = 0x9000290,

	_text_none = 0x400021c,
	_text_campaign = 0x800010b,
	_text_settings = 0x8000286,
	_text_controller_settings = 0x130002ef,
	_text_multiplayer_settings = 0x130002f0,
	_text_subtitles = 0x120002f1,
	_text_online_visibility = 0x120002f2,
	_text_voice_mask = 0xd000301,
	_text_voice_output = 0xc000302,

	/* answers to a request, on the message screen and in the menu of a player */
	_text_accept_friend_request = 0x150002b5,
	_text_decline_friend_request = 0x160002b6,
	_text_send_feedback = 0xd0002ac,

	_text_enabled = 0x7000183,
	_text_disabled = 0x8000184,

	/* the ranks in a clan */
	_text_clan_rank_lowest = 0x40002c6,
	_text_clan_rank_may_invite = 0x60002c7,
	_text_clan_rank_may_change_members = 0xd0002c8,
	_text_clan_rank_leader = 0x90002c9,

	_text_lobby_open = 0x4000201,
	_text_lobby_invite_only = 0xf000202,
	_text_lobby_closed = 0x6000203,

	_text_cooperative_campaign = 0x4000423,
	_text_no_team = 0x90001c6,
	_text_guest_of_account = 0x2d000231	/* a format: the number of the guest and the gamertag */
};

/* The game types, in the order in which the menus list them and in which the bitmap of their icons has them. No menu
   lists numbers 2 and 5. */
enum e_game_type_row
{
	_game_type_row_slayer = 0,
	_game_type_row_king_of_the_hill = 1,
	_game_type_row_oddball = 3,
	_game_type_row_juggernaut = 4,
	_game_type_row_capture_the_flag = 6,
	_game_type_row_assault = 7,
	_game_type_row_territories = 8,
	_game_type_icon_none = 10
};

/* The pages of a game variant's settings, by the number that finds one in the multiplayer globals
   (game_variant_settings_find_category). Three of the six rows of the variant editor and the lobby's rules open
   another page for each game type: the first number here plus the place of the type in this list. */
enum e_variant_settings_page_type
{
	_variant_page_type_capture_the_flag = 0,
	_variant_page_type_slayer,
	_variant_page_type_oddball,
	_variant_page_type_king_of_the_hill,
	_variant_page_type_juggernaut = 6,
	_variant_page_type_territories,
	_variant_page_type_assault,
	k_variant_page_type_count
};

enum e_variant_settings_page
{
	k_first_variant_score_page = 0,
	_variant_page_players = 0x09,
	_variant_page_vehicles = 0x0b,
	_variant_page_weapons = 0x0c,
	k_first_variant_own_page = 0x0d,
	k_first_variant_lobby_page = 0x16,
	k_first_variant_team_page = 0x1f
};

#endif
