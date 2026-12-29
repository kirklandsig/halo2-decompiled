/* Defines the glyphs and tokens used in menu and HUD text. The parser turns emoticons into
   pictures and expands tokens into values such as player names, scores and the lobby countdown.
   It also replaces private-use characters in received messages with hollow squares. */

#ifndef USER_INTERFACE_TEXT_PARSER_H
#define USER_INTERFACE_TEXT_PARSER_H

#include "base_definitions.h"

/* Private-use characters that the font draws as pictures. */
enum e_text_glyph
{
	_text_glyph_wink = 0xe000,
	_text_glyph_grin = 0xe001,
	_text_glyph_straight_face = 0xe002,
	_text_glyph_tongue_out = 0xe004,
	_text_glyph_new_content = 0xe007,
	_text_glyph_unknown_text_color = 0xe008,  /* The picture is unknown. It takes the text color. */
	_text_glyph_a_button = 0xe100,
	_text_glyph_b_button = 0xe101,
	_text_glyph_x_button = 0xe102,
	_text_glyph_y_button = 0xe103,
	_text_glyph_black_button = 0xe104,
	_text_glyph_white_button = 0xe105,
	_text_glyph_left_trigger = 0xe106,
	_text_glyph_right_trigger = 0xe107,
	_text_glyph_dpad_up = 0xe108,
	_text_glyph_dpad_down = 0xe109,
	_text_glyph_dpad_left = 0xe10a,
	_text_glyph_dpad_right = 0xe10b,
	_text_glyph_start_button = 0xe10c,
	_text_glyph_back_button = 0xe10d,
	_text_glyph_left_thumb = 0xe10e,
	_text_glyph_right_thumb = 0xe10f,
	_text_glyph_left_stick = 0xe110,
	_text_glyph_right_stick = 0xe111,
	_text_glyph_battle_rifle = 0xe112,
	_text_glyph_bomb = 0xe113,
	_text_glyph_brute_shot = 0xe114,
	_text_glyph_carbine = 0xe115,
	_text_glyph_flag = 0xe116,
	_text_glyph_flak_cannon = 0xe117,
	_text_glyph_flamethrower = 0xe118,
	_text_glyph_fuel_rod = 0xe119,
	_text_glyph_magnum = 0xe11a,
	_text_glyph_needler = 0xe11b,
	_text_glyph_oddball = 0xe11c,
	_text_glyph_plasma_pistol = 0xe11d,
	_text_glyph_plasma_rifle = 0xe11e,
	_text_glyph_plasma_sword = 0xe11f,
	_text_glyph_rocket_launcher = 0xe120,
	_text_glyph_shotgun = 0xe121,
	_text_glyph_smg = 0xe122,
	_text_glyph_sniper = 0xe123,
	_text_glyph_beam_rifle = 0xe124,
	_text_glyph_disintegrator = 0xe125,
	_text_glyph_sentinel_beam = 0xe126,
	_text_glyph_sentinel_needle = 0xe127,
	_text_glyph_sentinel_grenade = 0xe128,
	_text_glyph_sentinel_charge = 0xe129,
	_text_glyph_brute_rifle = 0xe12a,
	_text_glyph_silenced_smg = 0xe12b,
	_text_glyph_left_stick_frame_0 = 0xe12c,
	_text_glyph_left_stick_frame_1 = 0xe12d,
	_text_glyph_left_stick_frame_2 = 0xe12e,
	_text_glyph_right_stick_frame_0 = 0xe12f,
	_text_glyph_right_stick_frame_1 = 0xe130,
	_text_glyph_right_stick_frame_2 = 0xe131
};

/* The substitution table maps these characters to functions that supply the text or control glyph.
   The QoS (quality of service) tokens show network test results, including round-trip time (RTT).
   A hopper is the set of matchmaking rules for a playlist. */
enum e_text_token
{
	_text_token_map_name = 0xe408,
	_text_token_game_type = 0xe409,
	_text_token_variant_name = 0xe40a,
	_text_token_motion_sensor_enabled = 0xe40b,
	_text_token_teams_enabled = 0xe40c,
	_text_token_vehicle_set = 0xe40d,  /* Expands to empty text. */
	_text_token_weapon_set = 0xe40e,   /* Always uses the Normal difficulty label. */
	_text_token_player0_profile_name = 0xe40f,
	_text_token_player1_profile_name = 0xe410,
	_text_token_player2_profile_name = 0xe411,
	_text_token_player3_profile_name = 0xe412,
	_text_token_lobby_countdown = 0xe413,
	_text_token_countdown_delay_player = 0xe414,
	_text_token_build_number = 0xe415,  /* Expands to empty text. */
	_text_token_party_leader = 0xe416,
	_text_token_qos_probes_sent = 0xe417,
	_text_token_qos_probes_received = 0xe418,
	_text_token_qos_minimum_rtt = 0xe419,
	_text_token_qos_median_rtt = 0xe41a,
	_text_token_qos_download_bandwidth = 0xe41b,
	_text_token_qos_upload_bandwidth = 0xe41c,
	_text_token_qos_player_limit = 0xe41d,  /* Shows how many players the host can support. */
	_text_token_qos_nat_type = 0xe41e,
	_text_token_multiplayer_protocol = 0xe41f,
	/* The driver is the user who opens the online menu. The target is the player the menu acts on. */
	_text_token_driver_gamertag = 0xe420,
	_text_token_driver_clan_name = 0xe421,
	_text_token_hud_quantity = 0xe422,  /* Count in the current HUD message, such as rounds picked up. */
	_text_token_round_time_left = 0xe423,
	_text_token_target_gamertag = 0xe424,
	_text_token_game_player_count = 0xe425,
	_text_token_coop_level_name = 0xe426,
	_text_token_coop_level_description = 0xe427,
	_text_token_coop_difficulty = 0xe428,
	_text_token_player0_gamertag = 0xe429,
	_text_token_player1_gamertag = 0xe42a,
	_text_token_player2_gamertag = 0xe42b,
	_text_token_player3_gamertag = 0xe42c,
	_text_token_scoreboard_player_score = 0xe42d,
	_text_token_scoreboard_other_score = 0xe42e,
	_text_token_scoreboard_variant_name = 0xe42f,
	_text_token_scoreboard_time_left = 0xe430,
	_text_token_edited_profile_name = 0xe431,
	_text_token_qos_estimated_bandwidth = 0xe432,
	_text_token_player_profile_blocks = 0xe433,
	_text_token_game_variant_blocks = 0xe434,
	_text_token_playlist_blocks = 0xe435,    /* Always shows 0. */
	_text_token_saved_film_blocks = 0xe436,  /* Shows the fixed value k_saved_film_shown_blocks. */
	_text_token_target_clan_name = 0xe437,
	_text_token_target_game_title = 0xe438,
	_text_token_hopper_name = 0xe43a,
	_text_token_hopper_description = 0xe43b,
	_text_token_target_clan_level = 0xe43c,
	_text_token_driver_clan_level = 0xe43d,
	/* Local time and date when the displayed Xbox Live message was sent. Midnight is 0 in both formats. */
	_text_token_hour_12 = 0xe43e,
	_text_token_hour_24 = 0xe43f,
	_text_token_minute = 0xe440,
	_text_token_day = 0xe441,
	_text_token_month = 0xe442,
	_text_token_year = 0xe443,
	_text_token_saved_game_size = 0xe444,  /* Size of a saved film in storage blocks. */
	_text_token_minimum_storage_blocks = 0xe445,
	_text_token_jump_binding = 0xe446,
	_text_token_switch_grenade_binding = 0xe447,
	_text_token_action_reload_binding = 0xe448,
	_text_token_switch_weapon_binding = 0xe449,
	_text_token_melee_attack_binding = 0xe44a,
	_text_token_flashlight_binding = 0xe44b,
	_text_token_throw_grenade_binding = 0xe44c,
	_text_token_fire_binding = 0xe44d,
	_text_token_start_binding = 0xe44e,
	_text_token_back_binding = 0xe44f,
	_text_token_crouch_binding = 0xe450,
	_text_token_scope_zoom_binding = 0xe451,
	_text_token_lean_left_binding = 0xe452,
	_text_token_lean_right_binding = 0xe453,
	_text_token_accept_binding = 0xe454,
	_text_token_cancel_binding = 0xe455,
	_text_token_move_stick = 0xe456,
	_text_token_look_stick = 0xe457,
	_text_token_hud_betraying_player = 0xe458,
	_text_token_animated_left_thumbstick = 0xe459,
	_text_token_animated_right_thumbstick = 0xe45a,
	_text_token_matchmaking_countdown = 0xe45b,
	_text_token_new_content = 0xe45c,
	_text_token_map_load_percent = 0xe45d,
	_text_token_dual_fire_binding = 0xe45e
};

/* Replaces private-use characters with hollow squares up to count or the first zero. */
void __fastcall parse_replace_private_use_characters(word *string, long count);

/* Expands tokens and converts emoticons in a zero-terminated string. maximum_length is the buffer
   capacity in words, including the final zero. Skips changes that would exceed it.
   Scans inserted text after its first character. An empty replacement skips the next character.
   Replacing an emoticon reads one or two words past the terminator, so those must be readable. */
void __fastcall parse_text_substitutions(word *string, long maximum_length);

/* Copies up to 255 characters, expands them and writes back to the same 256-word buffer.
   The final word is always zero. */
void __fastcall parse_text(word *string);

#endif
