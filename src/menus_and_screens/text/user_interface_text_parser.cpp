// @flags /O1 /Oi /arch:SSE /Gr
/* Expands special characters in screen text. The private use range, which Unicode leaves to each program,
   includes controller glyphs (pictures in the font) and tokens, characters that stand for values such as the
   map name, game type, gamertag and time. Emoticons become glyphs too. In received messages,
   parse_replace_private_use_characters replaces private characters with squares.
   Start at parse_text_substitutions, near the end, or at parse_text, which calls it for a string of up to
   255 characters. Most functions before them write the text for one of the tokens in
   g_ui_text_substitutions_table. */
#include "string_handles.h"
#include "saved_game_variant_types.h"
#include "view_context_storage.h"

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <wchar.h>
#include "globals.h"
#include "data_array.h"
#include "screen_widgets.h"
#include "window_channels.h"
#include "friends_and_clan_lists.h"

#include "user_interface_text_parser.h"
#include "name_buffer.h"
#include "unicode_characters.h"
#include "unicode_strings.h"
#include "unicode_string_format.h"
#include "ui_drawing_and_resources.h"
#include "localized_string_tables.h"
#include "session_local_users.h"
#include "party_and_match_sessions.h"
#include "matchmaking_hopper_list.h"
#include "matchmaking_hopper.h"
#include "network_qos.h"
#include "map_tags_and_load_progress.h"
#include "session_lobby.h"
#include "window_manager.h"
#include "level_catalog.h"
#include "localized_definition_text.h"
#include "record_pool.h"
#include "player_slot_online_status.h"
#include "player_datum.h"
#include "hud_status.h"
#include "local_player_lookup.h"
#include "saved_game_storage_blocks.h"
#include "new_hud_state_and_layouts.h"
#include "game_engine_shared_rules.h"
#include "hs_game_evaluators.h"
#include "online_content.h"
#include "ui_definition.h"
#include "gamepad_preferences.h"
#include "gamepad_buttons.h"
#include "settings_menu_rows.h"
#include "online_player_status_texts.h"
#include "game_loop.h"
#include "game_time_conversion.h"
#include "window_manager_variables.h"
#include "port_differences.h"

enum
{
	k_parse_buffer_length = 0x100,
	k_parse_clock_capacity = 0x14,
	k_parse_game_title_capacity = 0x40
};

struct s_campaign_path_entry;

#include "player_profile_storage.h"

struct s_player_clan_roster_entry;
void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);

/* Some tokens reuse cached values when the session has none. The parser updates
   the cache before checking whether the replacement fits. */
wchar_t g_parse_last_map_name[k_parse_buffer_length];
/* The game type buffer immediately follows the variant name buffer. parse_gametype writes the game type
   starting one buffer length from the start of the variant name. The PC version therefore keeps both
   buffers in one array. The original's code needs two variables. */
wchar_t g_parse_last_variant_name[PORT_OR_CONSOLE(2 * k_parse_buffer_length, k_parse_buffer_length)];
CONSOLE_ONLY(wchar_t g_parse_last_gametype_name[k_parse_buffer_length];)
wchar_t g_parse_last_leader_name[k_parse_buffer_length];
long g_parse_last_hopper_index;
long g_parse_last_player_count;
long g_parse_last_protocol_name_id;

/* Writes replacement text into an empty 256-character buffer. text_token identifies
   the special character so one procedure can handle several. Empty text removes it. */
typedef void (__stdcall *text_parse_proc)(long text_token, word *buffer);

/* Each entry pairs a name and character code with a procedure that supplies text. Glyphs need none.
   Nothing reads the names. The parser finds an entry by its character. */
struct s_text_parse_entry
{
	const wchar_t *name;
	long character;
	text_parse_proc proc;
};

/* A face as the player types it and the character that replaces it. */
struct s_emoticon
{
	const wchar_t *text;
	long character;
};

/* Returns the session's game variant, or the variant being edited if the session has none. */
static inline s_game_variant *get_game_variant()
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();

	if (!variant)
	{
		variant = &g_window_manager.edited_variant;
	}
	return variant;
}

/* Copies text into a 256-word buffer. The name buffer and the parser use the same 16-bit characters. */
static inline void parse_copy(word *buffer, const wchar_t *string)
{
	name_buffer_set((s_name_buffer *)buffer, string);
}

/* Turns the private use characters among the first count characters of a string into boxes. */
// @retail 0x22d28d
void parse_replace_private_use_characters(word *string, long count)
{
	while (count > 0 && *string)
	{
		if (unicode_character_is_private_use(*string))
		{
			*string = k_hollow_square;
		}
		string++;
		count--;
	}
}

/* Shows the session's map name, falling back to the campaign level selected
   in the menus and then to the cached name. */
// @retail 0x22d5a7
void __stdcall parse_mapname(long text_token, word *buffer)
{
	long campaign_id;
	long map_id;
	const wchar_t *name;

	// The campaign ID tells which map list to search.
	if (session_lobby_get_map(&campaign_id, &map_id))
	{
		if (campaign_id != NONE)
		{
			s_campaign_level_entry *level = level_find_campaign_definition(map_id);

			if (!level)
			{
				goto fallback;
			}
			name = level_get_campaign_name(level);
		}
		else
		{
			s_multiplayer_level_entry *map = level_find_multiplayer_map(map_id);

			if (!map)
			{
				goto fallback;
			}
			name = level_get_multiplayer_name(map);
		}
		if (name)
		{
			goto copy;
		}
	}
fallback:
	// The menu selection can be the default level.
	if (g_window_manager.campaign_id == NONE || g_window_manager.campaign_map_id == NONE)
	{
		goto done;
	}
	{
		s_campaign_level_entry *level = level_find_campaign_definition(g_window_manager.campaign_map_id);

		if (!level)
		{
			goto done;
		}
		name = level_get_campaign_name(level);
		if (!name)
		{
			goto done;
		}
	}
copy:
	parse_copy((word *)g_parse_last_map_name, name);
done:
	// The cached name starts empty.
	parse_copy(buffer, g_parse_last_map_name);
}

/* Shows the game type of the session's variant or the one being edited. An inactive
   engine means campaign. An unknown engine or unavailable string data leaves the
   cached name intact. A missing entry in a loaded table clears it. */
// @retail 0x22d456
void __stdcall parse_gametype(long text_token, word *buffer)
{
	s_ui_globals_definition *globals = ui_definition_get();

	if (globals)
	{
		s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();
		long string_list_index = globals->game_type_string_list_index;
		long name_id;

		if (!variant)
		{
			variant = &g_window_manager.edited_variant;
		}

		switch (variant->engine_type)
		{
		case _match_engine_inactive:
			name_id = _text_campaign;
			break;
		case _match_engine_capture_the_flag:
			name_id = _match_engine_label_capture_the_flag;
			break;
		case _match_engine_assault:
			name_id = _match_engine_label_assault;
			break;
		case _match_engine_slayer:
			name_id = _match_engine_label_slayer;
			break;
		case _match_engine_oddball:
			name_id = _match_engine_label_oddball;
			break;
		case _match_engine_king_of_the_hill:
			name_id = _match_engine_label_king_of_the_hill;
			break;
		case _match_engine_juggernaut:
			name_id = _match_engine_label_juggernaut;
			break;
		case _match_engine_territories:
			name_id = _match_engine_label_territories;
			break;
		default:
			goto done;
		}
		// One buffer length past the variant name lies the cached game type (see g_parse_last_variant_name).
		localized_text_copy(string_list_index, name_id, (word *)&g_parse_last_variant_name[k_parse_buffer_length]);
	}
done:
	parse_copy(buffer, PORT_OR_CONSOLE(g_parse_last_variant_name + k_parse_buffer_length, g_parse_last_gametype_name));
}

/* Shows the name of the session's variant or, if there is none, of the variant being edited. */
// @retail 0x22d503
void __stdcall parse_variant(long text_token, word *buffer)
{
	parse_copy((word *)g_parse_last_variant_name, get_game_variant()->name);
	parse_copy(buffer, g_parse_last_variant_name);
}

/* Shows the name of the party's matchmaking hopper. A hopper holds a playlist's matchmaking
   settings. Without a selection it uses the last selection seen by either hopper parser, or hopper 0
   if neither has seen one. The cache takes a new selection before the lookup. A failed lookup gives an empty name. */
// @retail 0x22d52e
void __stdcall parse_hopper_name(long text_token, word *buffer)
{
	word name[k_matchmaking_hopper_name_length];
	long hopper = network_session_interface_get_hopper_index();

	if (hopper != NONE)
	{
		g_parse_last_hopper_index = hopper;
	}
	if (matchmaking_hopper_get_name(g_parse_last_hopper_index, name))
	{
		parse_copy(buffer, name);
	}
}

/* Shows the hopper description using the same selection and shared index as
   parse_hopper_name. A failed lookup gives an empty description. */
// @retail 0x22d566
void __stdcall parse_hopper_description(long text_token, word *buffer)
{
	word description[k_matchmaking_hopper_description_length];
	long hopper = network_session_interface_get_hopper_index();

	if (hopper != NONE)
	{
		g_parse_last_hopper_index = hopper;
	}
	if (matchmaking_hopper_get_description(g_parse_last_hopper_index, description))
	{
		parse_copy(buffer, description);
	}
}

/* Shows whether the session's variant has the motion sensor on. Without a variant it shows as off.
   The buffer pointer is volatile here and in parse_teams_enabled to match the original's code. */
// @retail 0x22d62b
void __stdcall parse_motion_sensor_enabled(long text_token, word *volatile buffer)
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();
	word *output = buffer;

	if (variant && TEST_FIELD_BIT(variant->motion_sensor_enabled))
	{
		ui_definition_get_string(_text_setting_on, output);
	}
	else
	{
		ui_definition_get_string(_text_setting_off, output);
	}
}

/* Shows whether the session's variant has teams. Without a variant they show as disabled. */
// @retail 0x22d655
void __stdcall parse_teams_enabled(long text_token, word *volatile buffer)
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();
	word *output = buffer;

	if (variant && TEST_FIELD_BIT(variant->teams_enabled))
	{
		ui_definition_get_string(_text_enabled, output);
	}
	else
	{
		ui_definition_get_string(_text_disabled, output);
	}
}

/* Writes nothing, so that the tokens for the vehicle set and the build number vanish from the text. */
// @retail 0x22d82c
void __stdcall parse_nothing(long text_token, word *buffer)
{
}

/* Shows the label for normal difficulty, whatever weapon set the variant specifies. */
// @retail 0x22d67c
void __stdcall parse_weapon_set(long text_token, word *buffer)
{
	ui_definition_get_string(_text_difficulty_normal, buffer);
}

/* Four characters show the profile names for the four controller slots, blank if signed out.
   Other characters show the profile being edited. The slot lookup writes the file index
   or NONE into text_token, which is then unused. */
// @retail 0x22d68f
void __stdcall parse_player_profile_name(long text_token, word *buffer)
{
	s_player_profile profile;
	long controller_index;

	switch (text_token)
	{
	default:
		controller_index = NONE;
		break;
	case _text_token_player0_profile_name:
		controller_index = 0;
		break;
	case _text_token_player1_profile_name:
		controller_index = 1;
		break;
	case _text_token_player2_profile_name:
		controller_index = 2;
		break;
	case _text_token_player3_profile_name:
		controller_index = 3;
		break;
	}
	if (controller_index == NONE)
	{
		parse_copy(buffer, (wchar_t *)g_window_manager.profile_edit.settings.name);
		return;
	}
	player_slot_get_profile(controller_index, &profile, &text_token);
	parse_copy(buffer, profile.name);
}

/* Shows the gamertag for one of the four controller slots. Any other character also selects the fourth slot. */
// @retail 0x22d6ee
void __stdcall parse_player_gamertag(long text_token, word *buffer)
{
	XONLINE_USER user;
	long controller_index;

	switch (text_token)
	{
	case _text_token_player0_gamertag:
		controller_index = 0;
		break;
	case _text_token_player1_gamertag:
		controller_index = 1;
		break;
	case _text_token_player2_gamertag:
		controller_index = 2;
		break;
	default:
		controller_index = 3;
		break;
	}
	// The slot lookup takes a dword pointer but writes a whole XONLINE_USER.
	player_slot_get_online_user(controller_index, (dword *)&user);
	ascii_string_to_unicode(user.szGamertag, buffer, k_parse_buffer_length);
}

/* Shows minutes and seconds when the lobby reports a countdown, including matchmaking.
   Otherwise shows 0:00 while the party's own game starts or runs, and dashes elsewhere.
   Another lobby status can hide a running countdown. */
// @retail 0x22d730
void __stdcall parse_countdown(long text_token, word *buffer)
{
	if (session_lobby_is_counting_down_starting_or_playing())
	{
		long seconds = session_lobby_countdown_seconds();
		long minutes = seconds / k_seconds_per_minute;

		unicode_string_format(buffer, (const word *)L"%d:%02d", minutes, seconds - minutes * k_seconds_per_minute);
	}
	else
	{
		parse_copy(buffer, L"-:--");
	}
}

/* Shows the match countdown in seconds during match start, or dashes if unavailable
   or outside that state. */
// @retail 0x22d775
void __stdcall parse_matchmaking_countdown(long text_token, word *buffer)
{
	long seconds = network_session_manager_get_countdown_seconds();

	if (seconds != NONE)
	{
		unicode_string_format(buffer, (const word *)L":%02d", seconds);
	}
	else
	{
		parse_copy(buffer, L":--");
	}
}

/* Shows the new content glyph when a check finds unseen downloads. The next check clears the flag
   before it asks the service, even if that request fails. */
// @retail 0x22d7a1
void __stdcall parse_new_content(long text_token, word *buffer)
{
	if (g_online_offering_has_unseen_downloads)
	{
		unicode_string_format(buffer, (const word *)L"%c", _text_glyph_new_content);
	}
	else
	{
		buffer[0] = 0;
	}
}

#define k_map_progress_to_percent 100.0f

/* Shows weighted copy progress for the campaign map and its dependencies in whole
   percent. A missing or failed map gives zero. Failed dependencies and the
   introduction's shared campaign map count as complete. */
// @retail 0x22d7ce
void __stdcall parse_map_load_percent(long text_token, word *buffer)
{
	real progress = 0.0f;
	s_campaign_path_entry *entry = window_manager_get_campaign_map();

	if (entry)
	{
		progress = map_load_get_progress((byte *)entry->map_path,
			_map_load_progress_fraction, _map_type_campaign);
	}
	unicode_string_format(buffer, (const word *)L"%d", (long)(progress * k_map_progress_to_percent));
}

/* Shows the player delaying the countdown while the delay is active and the party has that player's details. */
// @retail 0x22d80b
void __stdcall parse_name_of_last_person_to_delay_countdown(long text_token, word *buffer)
{
	long player_index = network_session_interface_find_delaying_player();

	if (player_index != NONE)
	{
		s_player_properties *player = (s_player_properties *)session_party_get_player_properties(player_index);

		if (player)
		{
			parse_copy(buffer, player->name);
		}
	}
}

/* Shows the name of the party leader, or the cached name if none is available. Leadership belongs to a
   machine, so the name is that of the first player in the roster on the leader's machine. */
// @retail 0x22d82f
void __stdcall parse_leader(long text_token, word *buffer)
{
	long player_index = session_party_get_leader();

	if (player_index != NONE)
	{
		s_player_properties *player = (s_player_properties *)session_party_get_player_properties(player_index);

		if (player)
		{
			parse_copy((word *)g_parse_last_leader_name, player->name);
		}
	}
	parse_copy(buffer, g_parse_last_leader_name);
}

#define k_kilobits_per_bit (1.0f / 1024.0f)

/* Shows the requested result of the network test (QoS, quality of service). Round trip times (RTT) are in
   milliseconds and rates in kilobits per second. The NAT type, a measure of how freely the router lets other
   machines connect, appears as its number. Only nonzero upload and download rates get a decimal place.
   Without a probe result every token shows zero. */
// @retail 0x22d85f
void __stdcall parse_qos(long text_token, word *buffer)
{
	s_qos_result qos;
	long estimated_bandwidth;
	long player_limit;
	long nat_type;
	long value = 0;
	real kilobits;

	if (network_session_interface_get_connection_probe((byte *)&qos, &nat_type, &estimated_bandwidth,
		&player_limit))
	{
		switch (text_token)
		{
		case _text_token_qos_probes_sent:
			value = qos.probes_sent;
			break;
		case _text_token_qos_probes_received:
			value = qos.probes_received;
			break;
		case _text_token_qos_minimum_rtt:
			value = qos.rtt_minimum;
			break;
		case _text_token_qos_median_rtt:
			value = qos.rtt_median;
			break;
		case _text_token_qos_download_bandwidth:
			kilobits = (real)qos.downstream_bits_per_second * k_kilobits_per_bit;
			goto print_real;
		case _text_token_qos_upload_bandwidth:
			kilobits = (real)qos.upstream_bits_per_second * k_kilobits_per_bit;
			goto print_real;
		case _text_token_qos_player_limit:
			value = player_limit;
			break;
		case _text_token_qos_nat_type:
			value = nat_type;
			break;
		case _text_token_qos_estimated_bandwidth:
			// The estimate appears in whole kilobits per second.
			value = (long)((real)estimated_bandwidth * k_kilobits_per_bit);
			break;
		}
	}
	unicode_string_format(buffer, (const word *)L"%d", value);
	return;

print_real:
	// A zero rate appears without a decimal point.
	if (kilobits != 0.0f)
	{
		unicode_string_format(buffer, (const word *)L"%.1f", (double)kilobits);
		return;
	}
	unicode_string_format(buffer, (const word *)L"%d", value);
}

/* String IDs of the texts that name the network and the kind of game of a lobby. */
enum
{
	_text_protocol_local_campaign = 0x100005be,
	_text_protocol_local_custom_game = 0x120005c0,
	_text_protocol_system_link_campaign = 0x100005c1,
	_text_protocol_system_link_custom_game = 0x120005c3,
	_text_protocol_online_campaign = 0x90005c4,
	_text_protocol_online_custom_game = 0xb0005c6,
	_text_protocol_matchmaking = 0xe0005c8
};

/* Shows the lobby's network and game type. An unknown mode reuses the last
   string ID in the current language. */
// @retail 0x22d93b
void __stdcall parse_active_multiplayer_protocol(long text_token, word *buffer)
{
	long name_id;

	switch (session_lobby_get_mode())
	{
	case _lobby_mode_local_campaign:
		name_id = _text_protocol_local_campaign;
		break;
	case _lobby_mode_local_custom_game:
		name_id = _text_protocol_local_custom_game;
		break;
	case _lobby_mode_system_link_campaign:
		name_id = _text_protocol_system_link_campaign;
		break;
	case _lobby_mode_system_link_custom_game:
		name_id = _text_protocol_system_link_custom_game;
		break;
	case _lobby_mode_online_campaign:
		name_id = _text_protocol_online_campaign;
		break;
	case _lobby_mode_online_custom_game:
		name_id = _text_protocol_online_custom_game;
		break;
	case _lobby_mode_matchmaking:
		name_id = _text_protocol_matchmaking;
		break;
	default:
		goto unchanged;
	}
	g_parse_last_protocol_name_id = name_id;
unchanged:
	ui_definition_get_string(g_parse_last_protocol_name_id, buffer);
}

/* Shows the gamertag of the driver, the user who opened the online menu. */
// @retail 0x22d99e
void __stdcall parse_live_ui_driver_gamertag(long text_token, word *buffer)
{
	// The console's code has the address of szGamertag as a number. The PC version finds it in the window manager's copy
	// of XONLINE_USER, after the three double words of the user's account ID (XUID).
	ascii_string_to_unicode(
		PORT_OR_CONSOLE(((XONLINE_USER const *)g_window_manager.online_menu_user.data)->szGamertag, (const char *)0x54e438),
		buffer, k_parse_buffer_length);
}

/* Shows the cached clan name for the owner of the friends and clan lists,
   or nothing without a valid clan record. */
// @retail 0x22d9b4
void __stdcall parse_live_ui_driver_clan_name(long text_token, word *buffer)
{
	/* two bytes longer than an s_local_clan_info, to match the original's code */
	byte clan[k_local_clan_buffer_size];

	if (local_clan_get((s_local_clan_info *)clan))
	{
		parse_copy(buffer, ((s_local_clan_info *)clan)->name);
	}
}

/* Shows the quantity that belongs to the current HUD message, such as the rounds just picked up. */
// @retail 0x22d9e0
void __stdcall parse_hud_quantity(long text_token, word *buffer)
{
	long quantity = 0;

	if (text_token == _text_token_hud_quantity)
	{
		quantity = g_new_hud_state->text_count;
	}
	unicode_string_format(buffer, (const word *)L"%d", quantity);
}

/* Shows the name of the player who betrayed the one whose HUD is drawn, or ?? without one. */
// @retail 0x22da0d
void __stdcall parse_hud_betraying_player(long text_token, word *buffer)
{
	long player_index = NONE;

	if (text_token == _text_token_hud_betraying_player)
	{
		player_index = g_new_hud_state->betrayer_player_index;
	}
	unicode_string_format(buffer, (const word *)L"??");
	if (player_index != NONE)
	{
		byte *player = record_pool_lookup(g_player_records, player_index);

		if (player)
		{
			unicode_string_format(buffer, (const word *)L"%s", ((s_player_datum *)player)->name);
		}
	}
}

/* Shows the local score, rival score, variant name or clock from the HUD, or nothing
   without HUD status. Scores use team totals in team games and rounds won in single-point games. */
// @retail 0x22da65
void __stdcall parse_hud_scoreboard(long text_token, word *buffer)
{
	new_hud_get_score_text(text_token, (s_name_buffer *)buffer);
}

/* Shows the round clock, in multiplayer games only. */
// @retail 0x22da75
void __stdcall parse_ge_round_time_left(long text_token, word *buffer)
{
	word time[k_parse_clock_capacity];

	if (g_current_game->game_mode == _game_mode_multiplayer)
	{
		game_engine_get_clock_text(text_token, time, NUMBEROF(time));
		parse_copy(buffer, time);
	}
}

/* Shows the selected player's or friend's gamertag, a typed name or nothing. */
// @retail 0x22daa5
void __stdcall parse_target_player_gamertag(long text_token, word *buffer)
{
	s_target_player_selection selection;
	const char *gamertag;

	window_manager_get_target_player(&selection);
	gamertag = window_manager_get_target_gamertag(&selection);
	if (gamertag)
	{
		ascii_string_to_unicode(gamertag, buffer, k_parse_buffer_length);
	}
}

enum { k_shown_player_limit = 0x10 };

/* Shows the larger of the party and match counts, capped at 16. A nonpositive count leaves the
   last positive count on screen, or 0 if there has been none. */
// @retail 0x22dad1
void __stdcall parse_game_player_count(long text_token, word *buffer)
{
	/* String IDs of the numbers from 0 to 16 as texts (string_get_number_handle has more). */
	long names[k_shown_player_limit + 1];
	long count;

	names[0] = 0x100030a;
	names[1] = 0x100030b;
	names[2] = 0x100030c;
	names[3] = 0x100030d;
	names[4] = 0x100030e;
	names[5] = 0x100030f;
	names[6] = 0x1000310;
	names[7] = 0x1000311;
	names[8] = 0x1000312;
	names[9] = 0x1000313;
	names[10] = 0x2000314;
	names[11] = 0x2000315;
	names[12] = 0x2000316;
	names[13] = 0x2000317;
	names[14] = 0x2000318;
	names[15] = 0x2000319;
	names[16] = 0x200031a;

	/* The match count comes first and the larger count is read a second time, to match the original's code. */
	long match_count = session_match_player_count();
	count = (session_party_player_count() > match_count) ? session_party_player_count() : session_match_player_count();
	if (count >= 0)
	{
		if (count > k_shown_player_limit)
		{
			count = k_shown_player_limit;
		}
		if (count)
		{
			g_parse_last_player_count = count;
		}
	}
	ui_definition_get_string(names[g_parse_last_player_count], buffer);
}

/* Shows the name of the campaign level that the session is set to. */
// @retail 0x22db96
void __stdcall parse_coop_level_name(long text_token, word *buffer)
{
	long campaign_id = NONE;
	long map_id = NONE;

	buffer[0] = 0;
	session_lobby_get_map(&campaign_id, &map_id);
	if (campaign_id != NONE && map_id != NONE)
	{
		s_campaign_level_entry *level = level_find_campaign_definition(map_id);

		if (level)
		{
			parse_copy(buffer, level_get_campaign_name(level));
		}
	}
}

/* Shows the description of the campaign level that the session is set to. */
// @retail 0x22dbe0
void __stdcall parse_coop_level_description(long text_token, word *buffer)
{
	long campaign_id = NONE;
	long map_id = NONE;

	buffer[0] = 0;
	session_lobby_get_map(&campaign_id, &map_id);
	if (campaign_id != NONE && map_id != NONE)
	{
		s_campaign_level_entry *level = level_find_campaign_definition(map_id);

		if (level)
		{
			parse_copy(buffer, level_get_campaign_description(level));
		}
	}
}

/* Shows the session's campaign difficulty, defaulting to Normal. */
// @retail 0x22dc2a
void __stdcall parse_coop_difficulty(long text_token, word *buffer)
{
	long name_id;

	switch (network_session_interface_get_campaign_difficulty())
	{
	case _game_difficulty_easy:
		name_id = _text_difficulty_easy;
		break;
	case _game_difficulty_normal:
		name_id = _text_difficulty_normal;
		break;
	case _game_difficulty_heroic:
		name_id = _text_difficulty_heroic;
		break;
	case _game_difficulty_legendary:
		name_id = _text_difficulty_legendary;
		break;
	default:
		name_id = _text_difficulty_normal;
		break;
	}
	ui_definition_get_string(name_id, buffer);
}

/* The fixed number shown for saved_film_blocks, 77,771,234. The size of a film is shown for saved_game_size. */
enum { k_saved_film_shown_blocks = 0x4a2b1e2 };

/* Shows the estimated number of 16 KB blocks that a save takes, including overhead. The save is a player
   profile, a game variant or, for saved_game_size, the space reserved for one saved film. The minimum covers
   a profile, a variant, a film and one extra block. saved_film_blocks shows a fixed number.
   playlist_blocks shows 0. */
// @retail 0x22dc68
void __stdcall parse_blocks(long text_token, word *buffer)
{
	long blocks = 0;

	switch (text_token)
	{
	case _text_token_player_profile_blocks:
		blocks = saved_game_file_type_size_in_blocks(_saved_game_type_profile);
		break;
	case _text_token_game_variant_blocks:
		blocks = saved_game_file_type_size_in_blocks(k_saved_game_file_first_variant_type);
		break;
	case _text_token_saved_film_blocks:
		blocks = k_saved_film_shown_blocks;
		break;
	case _text_token_saved_game_size:
		blocks = saved_film_size_in_blocks();
		break;
	case _text_token_minimum_storage_blocks:
		blocks = minimal_storage_size_in_blocks();
		break;
	}
	unicode_string_format(buffer, (const word *)L"%d", blocks);
}

/* When each picture of a moving stick begins, in milliseconds, and when the first one comes again. */
enum
{
	k_stick_second_frame_time = 166,
	k_stick_third_frame_time = 333,
	k_stick_cycle_time = 500
};

/* Shows the current frame of a three-frame stick press. */
// @retail 0x22e1ed
void __stdcall parse_animating_thumbstick(long text_token, word *buffer)
{
	word character[2];
	// Both sticks follow the same half-second cycle.
	dword phase = g_window_manager_time_ms % k_stick_cycle_time;

	if (phase < k_stick_second_frame_time)
	{
		switch (text_token)
		{
		case _text_token_animated_left_thumbstick:
			character[0] = _text_glyph_left_stick_frame_0;
			break;
		case _text_token_animated_right_thumbstick:
			character[0] = _text_glyph_right_stick_frame_0;
			break;
		default:
			character[0] = '?';
			break;
		}
	}
	else if (phase < k_stick_third_frame_time)
	{
		switch (text_token)
		{
		case _text_token_animated_left_thumbstick:
			character[0] = _text_glyph_left_stick_frame_1;
			break;
		case _text_token_animated_right_thumbstick:
			character[0] = _text_glyph_right_stick_frame_1;
			break;
		default:
			character[0] = '?';
			break;
		}
	}
	else
	{
		switch (text_token)
		{
		case _text_token_animated_left_thumbstick:
			character[0] = _text_glyph_left_stick_frame_2;
			break;
		case _text_token_animated_right_thumbstick:
			character[0] = _text_glyph_right_stick_frame_2;
			break;
		default:
			character[0] = '?';
			break;
		}
	}
	character[1] = 0;
	parse_copy(buffer, character);
}

/* Returns the button for an action. NONE means fire the second weapon, using the
   left trigger if the right fires the first weapon, otherwise the right trigger. */
PRIVATE __forceinline long parse_button_resolve_binding(s_gamepad_preferences const *layout, char action)
{
	if (action != NONE)
	{
		return (byte)layout->button_map[action];
	}
	else if (layout->button_map[_gamepad_action_fire] == _gamepad_button_right_trigger)
	{
		return _gamepad_button_left_trigger;
	}
	return _gamepad_button_right_trigger;
}

/* parse_button and parse_stick below read the player's button map and stick layout from
   g_input_gamepad_globals. It is an array of bytes that holds an s_player_gamepad_storage, which starts with
   the preferences of the four controllers. */

/* Shows the button or animated stick press bound to the action for the player whose view is drawn.
   A missing player or unknown button gives "?". No controller leaves the buffer untouched. */
// @retail 0x22dcbc
void __stdcall parse_button(long text_token, word *buffer)
{
	long player_index = player_get_index(g_render_view_storage.view_context.local_user);
	char action;
	word character[2];

	/* the action that the character names */
	switch (text_token)
	{
	case _text_token_jump_binding:
		action = _gamepad_action_jump;
		break;
	case _text_token_switch_grenade_binding:
		action = _gamepad_action_switch_grenade;
		break;
	case _text_token_action_reload_binding:
		action = _gamepad_action_use_or_reload;
		break;
	case _text_token_switch_weapon_binding:
		action = _gamepad_action_switch_weapon;
		break;
	case _text_token_melee_attack_binding:
		action = _gamepad_action_melee;
		break;
	case _text_token_flashlight_binding:
		action = _gamepad_action_flashlight;
		break;
	case _text_token_throw_grenade_binding:
		action = _gamepad_action_throw_grenade;
		break;
	case _text_token_fire_binding:
		action = _gamepad_action_fire;
		break;
	case _text_token_start_binding:
		action = _gamepad_action_start;
		break;
	case _text_token_back_binding:
		action = _gamepad_action_back;
		break;
	case _text_token_crouch_binding:
		action = _gamepad_action_crouch;
		break;
	case _text_token_scope_zoom_binding:
		action = _gamepad_action_zoom;
		break;
	case _text_token_lean_left_binding:
		action = _gamepad_action_lean_left;
		break;
	case _text_token_lean_right_binding:
		action = _gamepad_action_lean_right;
		break;
	case _text_token_accept_binding:
		action = _gamepad_action_accept;
		break;
	case _text_token_cancel_binding:
		action = _gamepad_action_cancel;
		break;
	case _text_token_dual_fire_binding:
		// The second weapon has no binding of its own.
		action = NONE;
		break;
	default:
		__assume(0);
	}

	/* the button that the player has for it */
	if (player_index != NONE)
	{
		s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & k_record_pool_index_mask];
		// The pointer to a pointer matches the original's code.
		s_player_datum *const *player_reference = &player;
		long controller_index = (*player_reference)->controller_index;

		if (controller_index != NONE)
		{
			s_gamepad_preferences layout;
			long button = _gamepad_button_right_trigger;
			word thumbstick[k_parse_buffer_length];

			thumbstick[0] = 0;
			character[1] = 0;
			// The player's layout determines which button the prompt shows.
			layout = ((s_player_gamepad_storage *)g_input_gamepad_globals)->preferences[controller_index];
			character[0] = '?';
			button = parse_button_resolve_binding(&layout, action);
			switch (button)
			{
			case _gamepad_button_a:
				character[0] = _text_glyph_a_button;
				break;
			case _gamepad_button_b:
				character[0] = _text_glyph_b_button;
				break;
			case _gamepad_button_x:
				character[0] = _text_glyph_x_button;
				break;
			case _gamepad_button_y:
				character[0] = _text_glyph_y_button;
				break;
			case _gamepad_button_black:
				character[0] = _text_glyph_black_button;
				break;
			case _gamepad_button_white:
				character[0] = _text_glyph_white_button;
				break;
			case _gamepad_button_left_trigger:
				character[0] = _text_glyph_left_trigger;
				break;
			case _gamepad_button_right_trigger:
				character[0] = _text_glyph_right_trigger;
				break;
			case _gamepad_button_pad_up:
				character[0] = _text_glyph_dpad_up;
				break;
			case _gamepad_button_pad_down:
				character[0] = _text_glyph_dpad_down;
				break;
			case _gamepad_button_pad_left:
				character[0] = _text_glyph_dpad_left;
				break;
			case _gamepad_button_pad_right:
				character[0] = _text_glyph_dpad_right;
				break;
			case _gamepad_button_start:
				character[0] = _text_glyph_start_button;
				break;
			case _gamepad_button_back:
				character[0] = _text_glyph_back_button;
				break;
			// A stick press shows the current frame of its animation.
			case _gamepad_button_left_stick:
				parse_animating_thumbstick(_text_token_animated_left_thumbstick, thumbstick);
				character[0] = thumbstick[0];
				break;
			case _gamepad_button_right_stick:
				parse_animating_thumbstick(_text_token_animated_right_thumbstick, thumbstick);
				character[0] = thumbstick[0];
				break;
			}
			parse_copy(buffer, character);
		}
	}
	else
	{
		// Without a player, the prompt shows a question mark.
		unicode_string_format(buffer, (const word *)L"?");
	}
}

/* Shows the glyph of the stick the player uses to move or look. In mixed layouts both sticks move and aim.
   The move glyph follows forward movement, and the look glyph follows looking up and down. */
// @retail 0x22df04
void __stdcall parse_stick(long text_token, word *buffer)
{
	long player_index = player_get_index(g_render_view_storage.view_context.local_user);
	word character[4];

	// The prompt stays empty if the player lacks a controller.
	memset(character, 0, sizeof(character));

	if (player_index != NONE)
	{
		s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & k_record_pool_index_mask];
		// The pointer to a pointer matches the original's code.
		s_player_datum *const *player_reference = &player;
		long controller_index = (*player_reference)->controller_index;

		if (controller_index != NONE)
		{
			s_gamepad_preferences layout =
				((s_player_gamepad_storage *)g_input_gamepad_globals)->preferences[controller_index];

			// The move and look prompts always show opposite sticks.
			if (text_token == _text_token_move_stick)
			{
				switch (layout.stick_layout)
				{
				case _stick_layout_default:
					character[0] = _text_glyph_left_stick;
					break;
				case _stick_layout_swapped:
					character[0] = _text_glyph_right_stick;
					break;
				case _stick_layout_look_sideways_on_left:
					character[0] = _text_glyph_left_stick;
					break;
				case _stick_layout_look_sideways_on_right:
					character[0] = _text_glyph_right_stick;
					break;
				}
			}
			else if (text_token == _text_token_look_stick)
			{
				switch (layout.stick_layout)
				{
				case _stick_layout_default:
					character[0] = _text_glyph_right_stick;
					break;
				case _stick_layout_swapped:
					character[0] = _text_glyph_left_stick;
					break;
				case _stick_layout_look_sideways_on_left:
					character[0] = _text_glyph_right_stick;
					break;
				case _stick_layout_look_sideways_on_right:
					character[0] = _text_glyph_left_stick;
					break;
				}
			}
		}
	}
	parse_copy(buffer, character);
}

/* The window manager passes the clan and membership records below as arrays of words. */

/* Shows the clan name of the target player, either a player or a friend. The text stays empty if the target or
   the clan has no ID. */
// @retail 0x22dfa9
void __stdcall parse_target_player_clan_name(long text_token, word *buffer)
{
	s_target_player_selection target;

	window_manager_get_target_player(&target);
	switch (target.type)
	{
	case _target_player_user:
		if (target.xuid.qwUserID)
		{
			goto selected;
		}
		return;
	case _target_player_friend:
		if (target.xuid.qwUserID)
		{
			goto selected;
		}
		return;
	default:
		return;
	}
selected:
	{
		// The window manager copies clan and membership records as words. The text needs the clan name.
		s_local_clan_info clan;
		s_target_clan_member_words membership;

		window_manager_get_target_clan((s_target_clan_words *)&clan, &membership);
		if (clan.clan_id)
		{
			parse_copy(buffer, clan.name);
		}
	}
}

/* Shows the selected player's game title, checking friends before clan members.
   A missing player or title ID gives empty text. A failed title lookup gives "?". */
// @retail 0x22e001
void __stdcall parse_target_player_game_title_name(long text_token, word *buffer)
{
	DWORD title_id;
	bool on_friends_list;
	bool on_clan_members_list;
	bool has_session_id;
	dword status_flags;
	{
		s_target_player_selection target;
		window_manager_get_target_player(&target);
		switch (target.type)
		{
		case _target_player_user:
			if (target.xuid.qwUserID)
			{
				goto selected;
			}
			return;
		case _target_player_friend:
			if (target.xuid.qwUserID)
			{
				goto selected;
			}
			return;
		default:
			return;
		}
selected:
		friends_lists_get_user(&target.xuid, &on_friends_list, &on_clan_members_list,
			&status_flags, &title_id, &has_session_id, NULL);
	}
	if (title_id)
	{
		word title[k_parse_game_title_capacity];
		title_name_get((wchar_t *)title, NUMBEROF(title), title_id);
		parse_copy(buffer, title);
	}
}

/* Shows the target player's rank in the clan. */
// @retail 0x22e06c
void __stdcall parse_target_player_clan_level(long text_token, word *buffer)
{
	s_local_clan_info clan;
	s_clan_membership membership;
	long name_id = _string_id_none;

	window_manager_get_target_clan((s_target_clan_words *)&clan, (s_target_clan_member_words *)&membership);
	if (clan.clan_id && membership.member_id)
	{
		switch (membership.rank)
		{
		case _clan_rank_lowest:
			name_id = _text_clan_rank_lowest;
			break;
		case _clan_rank_may_invite:
			name_id = _text_clan_rank_may_invite;
			break;
		case _clan_rank_may_change_members:
			name_id = _text_clan_rank_may_change_members;
			break;
		case _clan_rank_leader:
			name_id = _text_clan_rank_leader;
			break;
		}
	}
	ui_definition_get_string(name_id, buffer);
}

/* Shows the clan rank of the user whose friends list the game loads. */
// @retail 0x22e0df
void __stdcall parse_live_ui_driver_clan_level(long text_token, word *buffer)
{
	s_clan_membership membership;
	long name_id = _string_id_none;

	if (player_slot_get_clan_roster_entry(g_online_player_data.controller_index,
		(s_player_clan_roster_entry *)&membership) && membership.member_id)
	{
		switch (membership.rank)
		{
		case _clan_rank_lowest:
			name_id = _text_clan_rank_lowest;
			break;
		case _clan_rank_may_invite:
			name_id = _text_clan_rank_may_invite;
			break;
		case _clan_rank_may_change_members:
			name_id = _text_clan_rank_may_change_members;
			break;
		case _clan_rank_leader:
			name_id = _text_clan_rank_leader;
			break;
		}
	}
	ui_definition_get_string(name_id, buffer);
}

/* Shows the hour at which the online message on the screen was sent, from 0 to 23, or to 12 where the text asks
   for that; midnight is 0 there as well. */
// @retail 0x22e148
void __stdcall parse_hour(long text_token, word *buffer)
{
	short hour = g_window_manager.message_local_time.wHour;
	short shown = hour;

	if (text_token == _text_token_hour_12 && (word)hour > 12)
	{
		shown = hour - 12;
	}
	unicode_string_format(buffer, (const word *)L"%d", (word)shown);
}

/* Shows the minute at which the message was sent, with two digits. */
// @retail 0x22e179
void __stdcall parse_minute(long text_token, word *buffer)
{
	unicode_string_format(buffer, (const word *)L"%02d", g_window_manager.message_local_time.wMinute);
}

/* Shows the day of the month on which the message was sent. */
// @retail 0x22e196
void __stdcall parse_day(long text_token, word *buffer)
{
	unicode_string_format(buffer, (const word *)L"%d", g_window_manager.message_local_time.wDay);
}

/* Shows the number of the month in which the message was sent. */
// @retail 0x22e1b3
void __stdcall parse_month(long text_token, word *buffer)
{
	unicode_string_format(buffer, (const word *)L"%d", g_window_manager.message_local_time.wMonth);
}

/* Shows the year in which the message was sent. */
// @retail 0x22e1d0
void __stdcall parse_year(long text_token, word *buffer)
{
	unicode_string_format(buffer, (const word *)L"%d", g_window_manager.message_local_time.wYear);
}

/* The smile and frown use standard Unicode. The other four faces use private-use characters. */
enum
{
	k_smiling_face_character = 0x263b,
	k_frowning_face_character = 0x2639
};

/* What a player types for a face, with or without a nose. */
const s_emoticon g_parse_emoticon_table[] =
{
	{ L":)", k_smiling_face_character },
	{ L":-)", k_smiling_face_character },
	{ L":o)", k_smiling_face_character },
	{ L":P", _text_glyph_tongue_out },
	{ L":-P", _text_glyph_tongue_out },
	{ L":oP", _text_glyph_tongue_out },
	{ L":(", k_frowning_face_character },
	{ L":-(", k_frowning_face_character },
	{ L":o(", k_frowning_face_character },
	{ L":|", _text_glyph_straight_face },
	{ L":-|", _text_glyph_straight_face },
	{ L":o|", _text_glyph_straight_face },
	{ L":D", _text_glyph_grin },
	{ L":-D", _text_glyph_grin },
	{ L":oD", _text_glyph_grin },
	{ L";)", _text_glyph_wink },
	{ L";-)", _text_glyph_wink },
	{ L";o)", _text_glyph_wink }
};

/* The names of the glyphs and tokens in g_ui_text_substitutions_table, in the order of the table. */
extern wchar_t const g_parse_ampersand_name[] = L"&";
extern wchar_t const g_parse_a_button_glyph_name[] = L"a-button";
extern wchar_t const g_parse_b_button_glyph_name[] = L"b-button";
extern wchar_t const g_parse_x_button_glyph_name[] = L"x-button";
extern wchar_t const g_parse_y_button_glyph_name[] = L"y-button";
extern wchar_t const g_parse_black_button_glyph_name[] = L"black-button";
extern wchar_t const g_parse_white_button_glyph_name[] = L"white-button";
extern wchar_t const g_parse_left_trigger_glyph_name[] = L"left-trigger";
extern wchar_t const g_parse_right_trigger_glyph_name[] = L"right-trigger";
extern wchar_t const g_parse_dpad_up_glyph_name[] = L"dpad-up";
extern wchar_t const g_parse_dpad_down_glyph_name[] = L"dpad-down";
extern wchar_t const g_parse_dpad_left_glyph_name[] = L"dpad-left";
extern wchar_t const g_parse_dpad_right_glyph_name[] = L"dpad-right";
extern wchar_t const g_parse_start_button_glyph_name[] = L"start-button";
extern wchar_t const g_parse_back_button_glyph_name[] = L"back-button";
extern wchar_t const g_parse_left_thumb_glyph_name[] = L"left-thumb";
extern wchar_t const g_parse_right_thumb_glyph_name[] = L"right-thumb";
extern wchar_t const g_parse_left_stick_glyph_name[] = L"left-stick";
extern wchar_t const g_parse_right_stick_glyph_name[] = L"right-stick";
extern wchar_t const g_parse_map_name_token[] = L"mapname";
extern wchar_t const g_parse_game_type_token[] = L"gametype";
extern wchar_t const g_parse_variant_name_token[] = L"variant";
extern wchar_t const g_parse_hopper_name_token[] = L"hopper_name";
extern wchar_t const g_parse_hopper_description_token[] = L"hopper_description";
extern wchar_t const g_parse_motion_sensor_enabled_token[] = L"motion_sensor_enabled";
extern wchar_t const g_parse_teams_enabled_token[] = L"teams_enabled";
extern wchar_t const g_parse_vehicle_set_token[] = L"vehicle_set";
extern wchar_t const g_parse_weapon_set_token[] = L"weapon_set";
extern wchar_t const g_parse_player0_profile_name_token[] = L"player0_profile_name";
extern wchar_t const g_parse_player1_profile_name_token[] = L"player1_profile_name";
extern wchar_t const g_parse_player2_profile_name_token[] = L"player2_profile_name";
extern wchar_t const g_parse_player3_profile_name_token[] = L"player3_profile_name";
extern wchar_t const g_parse_player0_gamertag_token[] = L"player0_gamertag";
extern wchar_t const g_parse_player1_gamertag_token[] = L"player1_gamertag";
extern wchar_t const g_parse_player2_gamertag_token[] = L"player2_gamertag";
extern wchar_t const g_parse_player3_gamertag_token[] = L"player3_gamertag";
extern wchar_t const g_parse_lobby_countdown_token[] = L"countdown";
extern wchar_t const g_parse_countdown_delay_player_token[] = L"name_of_last_person_to_delay_countdown";
extern wchar_t const g_parse_build_number_token[] = L"build_number";
extern wchar_t const g_parse_party_leader_token[] = L"leader";
extern wchar_t const g_parse_qos_probes_sent_token[] = L"qprs";
extern wchar_t const g_parse_qos_probes_received_token[] = L"qprr";
extern wchar_t const g_parse_qos_minimum_rtt_token[] = L"qpimi";
extern wchar_t const g_parse_qos_median_rtt_token[] = L"qpime";
extern wchar_t const g_parse_qos_download_bandwidth_token[] = L"qbwd";
extern wchar_t const g_parse_qos_upload_bandwidth_token[] = L"qbwu";
// The console checker looks up the next string by its linker name in config/globals.csv.
#define g_parse_qos_player_limit_token g_parse_qos_maximum_machines_token
extern wchar_t const g_parse_qos_player_limit_token[] = L"qmaxm";
extern wchar_t const g_parse_qos_estimated_bandwidth_token[] = L"qebw";
extern wchar_t const g_parse_qos_nat_type_token[] = L"qnat";
extern wchar_t const g_parse_multiplayer_protocol_token[] = L"active_multiplayer_protocol";
extern wchar_t const g_parse_driver_gamertag_token[] = L"live_ui_driver_gamertag";
extern wchar_t const g_parse_driver_clan_name_token[] = L"live_ui_driver_clan_name";
extern wchar_t const g_parse_battle_rifle_glyph_name[] = L"battle_rifle";
extern wchar_t const g_parse_bomb_glyph_name[] = L"bomb";
extern wchar_t const g_parse_brute_shot_glyph_name[] = L"brute_shot";
extern wchar_t const g_parse_carbine_glyph_name[] = L"carbine";
extern wchar_t const g_parse_flag_glyph_name[] = L"flag";
extern wchar_t const g_parse_flak_cannon_glyph_name[] = L"flak_cannon";
extern wchar_t const g_parse_flamethrower_glyph_name[] = L"flamethrower";
extern wchar_t const g_parse_fuel_rod_glyph_name[] = L"fuel_rod";
extern wchar_t const g_parse_magnum_glyph_name[] = L"magnum";
extern wchar_t const g_parse_needler_glyph_name[] = L"needler";
extern wchar_t const g_parse_oddball_glyph_name[] = L"oddball";
extern wchar_t const g_parse_plasma_pistol_glyph_name[] = L"plasma_pistol";
extern wchar_t const g_parse_plasma_rifle_glyph_name[] = L"plasma_rifle";
extern wchar_t const g_parse_plasma_sword_glyph_name[] = L"plasma_sword";
extern wchar_t const g_parse_rocket_launcher_glyph_name[] = L"rocket_launcher";
extern wchar_t const g_parse_shotgun_glyph_name[] = L"shotgun";
extern wchar_t const g_parse_smg_glyph_name[] = L"smg";
extern wchar_t const g_parse_silenced_smg_glyph_name[] = L"silenced_smg";
extern wchar_t const g_parse_sniper_glyph_name[] = L"sniper";
extern wchar_t const g_parse_beam_rifle_glyph_name[] = L"beam_rifle";
extern wchar_t const g_parse_disintegrator_glyph_name[] = L"disintegrator";
extern wchar_t const g_parse_sentinel_beam_glyph_name[] = L"sentinel_beam_weapon";
extern wchar_t const g_parse_sentinel_needle_glyph_name[] = L"sentinel_needle_weapon";
extern wchar_t const g_parse_sentinel_grenade_glyph_name[] = L"sentinel_grenade_weapon";
extern wchar_t const g_parse_sentinel_charge_glyph_name[] = L"sentinel_charge_weapon";
extern wchar_t const g_parse_brute_rifle_glyph_name[] = L"brute_plasma_rifle";
extern wchar_t const g_parse_hud_quantity_token[] = L"hud_quantity";
extern wchar_t const g_parse_hud_betraying_player_token[] = L"hud_betraying_player";
extern wchar_t const g_parse_round_time_left_token[] = L"ge_round_time_left";
extern wchar_t const g_parse_target_gamertag_token[] = L"target_player_gamertag";
extern wchar_t const g_parse_game_player_count_token[] = L"game_player_count";
extern wchar_t const g_parse_coop_level_name_token[] = L"coop_level_name";
extern wchar_t const g_parse_coop_level_description_token[] = L"coop_level_description";
extern wchar_t const g_parse_coop_difficulty_token[] = L"coop_difficulty";
extern wchar_t const g_parse_scoreboard_player_score_token[] = L"hud_scoreboard_player_score";
extern wchar_t const g_parse_scoreboard_other_score_token[] = L"hud_scoreboard_other_player_score";
extern wchar_t const g_parse_scoreboard_variant_name_token[] = L"hud_scoreboard_variant_name";
extern wchar_t const g_parse_scoreboard_time_left_token[] = L"hud_scoreboard_time_left";
extern wchar_t const g_parse_edited_profile_name_token[] = L"edit_player_profile_name";
extern wchar_t const g_parse_player_profile_blocks_token[] = L"player_profile_blocks";
extern wchar_t const g_parse_game_variant_blocks_token[] = L"game_variant_blocks";
extern wchar_t const g_parse_playlist_blocks_token[] = L"playlist_blocks";
extern wchar_t const g_parse_saved_film_blocks_token[] = L"saved_film_blocks";
extern wchar_t const g_parse_target_clan_name_token[] = L"target_player_clan_name";
extern wchar_t const g_parse_target_game_title_token[] = L"target_player_game_title_name";
extern wchar_t const g_parse_target_clan_level_token[] = L"target_player_clan_level";
extern wchar_t const g_parse_driver_clan_level_token[] = L"live_ui_driver_clan_level";
extern wchar_t const g_parse_hour_12_token[] = L"hour_12";
extern wchar_t const g_parse_hour_24_token[] = L"hour_24";
extern wchar_t const g_parse_minute_token[] = L"minute";
extern wchar_t const g_parse_day_token[] = L"day";
extern wchar_t const g_parse_month_token[] = L"month";
extern wchar_t const g_parse_year_token[] = L"year";
extern wchar_t const g_parse_saved_game_size_token[] = L"saved_game_size";
extern wchar_t const g_parse_minimum_storage_blocks_token[] = L"total_minimal_storage_blocks";
extern wchar_t const g_parse_jump_binding_token[] = L"button_jump";
extern wchar_t const g_parse_switch_grenade_binding_token[] = L"button_switch_grenade";
extern wchar_t const g_parse_action_reload_binding_token[] = L"button_action_reload";
extern wchar_t const g_parse_switch_weapon_binding_token[] = L"button_switch_weapon";
extern wchar_t const g_parse_melee_attack_binding_token[] = L"button_melee_attack";
extern wchar_t const g_parse_flashlight_binding_token[] = L"button_flashlight";
extern wchar_t const g_parse_throw_grenade_binding_token[] = L"button_throw_grenade";
extern wchar_t const g_parse_fire_binding_token[] = L"button_fire";
extern wchar_t const g_parse_start_binding_token[] = L"button_start";
extern wchar_t const g_parse_back_binding_token[] = L"button_back";
extern wchar_t const g_parse_crouch_binding_token[] = L"button_crouch";
extern wchar_t const g_parse_scope_zoom_binding_token[] = L"button_scope_zoom";
extern wchar_t const g_parse_lean_left_binding_token[] = L"button_lean_left";
extern wchar_t const g_parse_lean_right_binding_token[] = L"button_lean_right";
extern wchar_t const g_parse_accept_binding_token[] = L"button_accept";
extern wchar_t const g_parse_cancel_binding_token[] = L"button_cancel";
extern wchar_t const g_parse_move_stick_token[] = L"stick_move";
extern wchar_t const g_parse_look_stick_token[] = L"stick_look";
extern wchar_t const g_parse_animated_left_thumbstick_token[] = L"animating_left_thumbstick";
extern wchar_t const g_parse_animated_right_thumbstick_token[] = L"animating_right_thumbstick";
extern wchar_t const g_parse_matchmaking_countdown_token[] = L"matchmaking_countdown";
extern wchar_t const g_parse_new_content_token[] = L"new-content";
extern wchar_t const g_parse_map_load_percent_token[] = L"map_load_percent";
extern wchar_t const g_parse_dual_fire_binding_token[] = L"button_dual_fire";

/* Lists the names and character codes for tokens and fixed glyphs.
   The parser calls the procedure for a token and leaves characters without a procedure unchanged.
   Emoticons and stick animations supply their own glyphs. */
s_text_parse_entry g_ui_text_substitutions_table[] =
{
	{ g_parse_ampersand_name, '&', 0 },
	{ g_parse_a_button_glyph_name, _text_glyph_a_button, 0 },
	{ g_parse_b_button_glyph_name, _text_glyph_b_button, 0 },
	{ g_parse_x_button_glyph_name, _text_glyph_x_button, 0 },
	{ g_parse_y_button_glyph_name, _text_glyph_y_button, 0 },
	{ g_parse_black_button_glyph_name, _text_glyph_black_button, 0 },
	{ g_parse_white_button_glyph_name, _text_glyph_white_button, 0 },
	{ g_parse_left_trigger_glyph_name, _text_glyph_left_trigger, 0 },
	{ g_parse_right_trigger_glyph_name, _text_glyph_right_trigger, 0 },
	{ g_parse_dpad_up_glyph_name, _text_glyph_dpad_up, 0 },
	{ g_parse_dpad_down_glyph_name, _text_glyph_dpad_down, 0 },
	{ g_parse_dpad_left_glyph_name, _text_glyph_dpad_left, 0 },
	{ g_parse_dpad_right_glyph_name, _text_glyph_dpad_right, 0 },
	{ g_parse_start_button_glyph_name, _text_glyph_start_button, 0 },
	{ g_parse_back_button_glyph_name, _text_glyph_back_button, 0 },
	{ g_parse_left_thumb_glyph_name, _text_glyph_left_thumb, 0 },
	{ g_parse_right_thumb_glyph_name, _text_glyph_right_thumb, 0 },
	{ g_parse_left_stick_glyph_name, _text_glyph_left_stick, 0 },
	{ g_parse_right_stick_glyph_name, _text_glyph_right_stick, 0 },
	{ g_parse_map_name_token, _text_token_map_name, parse_mapname },
	{ g_parse_game_type_token, _text_token_game_type, parse_gametype },
	{ g_parse_variant_name_token, _text_token_variant_name, parse_variant },
	{ g_parse_hopper_name_token, _text_token_hopper_name, parse_hopper_name },
	{ g_parse_hopper_description_token, _text_token_hopper_description, parse_hopper_description },
	{ g_parse_motion_sensor_enabled_token, _text_token_motion_sensor_enabled, parse_motion_sensor_enabled },
	{ g_parse_teams_enabled_token, _text_token_teams_enabled, parse_teams_enabled },
	{ g_parse_vehicle_set_token, _text_token_vehicle_set, parse_nothing },
	{ g_parse_weapon_set_token, _text_token_weapon_set, parse_weapon_set },
	{ g_parse_player0_profile_name_token, _text_token_player0_profile_name, parse_player_profile_name },
	{ g_parse_player1_profile_name_token, _text_token_player1_profile_name, parse_player_profile_name },
	{ g_parse_player2_profile_name_token, _text_token_player2_profile_name, parse_player_profile_name },
	{ g_parse_player3_profile_name_token, _text_token_player3_profile_name, parse_player_profile_name },
	{ g_parse_player0_gamertag_token, _text_token_player0_gamertag, parse_player_gamertag },
	{ g_parse_player1_gamertag_token, _text_token_player1_gamertag, parse_player_gamertag },
	{ g_parse_player2_gamertag_token, _text_token_player2_gamertag, parse_player_gamertag },
	{ g_parse_player3_gamertag_token, _text_token_player3_gamertag, parse_player_gamertag },
	{ g_parse_lobby_countdown_token, _text_token_lobby_countdown, parse_countdown },
	{ g_parse_countdown_delay_player_token, _text_token_countdown_delay_player,
		parse_name_of_last_person_to_delay_countdown },
	{ g_parse_build_number_token, _text_token_build_number, parse_nothing },
	{ g_parse_party_leader_token, _text_token_party_leader, parse_leader },
	{ g_parse_qos_probes_sent_token, _text_token_qos_probes_sent, parse_qos },
	{ g_parse_qos_probes_received_token, _text_token_qos_probes_received, parse_qos },
	{ g_parse_qos_minimum_rtt_token, _text_token_qos_minimum_rtt, parse_qos },
	{ g_parse_qos_median_rtt_token, _text_token_qos_median_rtt, parse_qos },
	{ g_parse_qos_download_bandwidth_token, _text_token_qos_download_bandwidth, parse_qos },
	{ g_parse_qos_upload_bandwidth_token, _text_token_qos_upload_bandwidth, parse_qos },
	{ g_parse_qos_player_limit_token, _text_token_qos_player_limit, parse_qos },
	{ g_parse_qos_estimated_bandwidth_token, _text_token_qos_estimated_bandwidth, parse_qos },
	{ g_parse_qos_nat_type_token, _text_token_qos_nat_type, parse_qos },
	{ g_parse_multiplayer_protocol_token, _text_token_multiplayer_protocol, parse_active_multiplayer_protocol },
	{ g_parse_driver_gamertag_token, _text_token_driver_gamertag, parse_live_ui_driver_gamertag },
	{ g_parse_driver_clan_name_token, _text_token_driver_clan_name, parse_live_ui_driver_clan_name },
	{ g_parse_battle_rifle_glyph_name, _text_glyph_battle_rifle, 0 },
	{ g_parse_bomb_glyph_name, _text_glyph_bomb, 0 },
	{ g_parse_brute_shot_glyph_name, _text_glyph_brute_shot, 0 },
	{ g_parse_carbine_glyph_name, _text_glyph_carbine, 0 },
	{ g_parse_flag_glyph_name, _text_glyph_flag, 0 },
	{ g_parse_flak_cannon_glyph_name, _text_glyph_flak_cannon, 0 },
	{ g_parse_flamethrower_glyph_name, _text_glyph_flamethrower, 0 },
	{ g_parse_fuel_rod_glyph_name, _text_glyph_fuel_rod, 0 },
	{ g_parse_magnum_glyph_name, _text_glyph_magnum, 0 },
	{ g_parse_needler_glyph_name, _text_glyph_needler, 0 },
	{ g_parse_oddball_glyph_name, _text_glyph_oddball, 0 },
	{ g_parse_plasma_pistol_glyph_name, _text_glyph_plasma_pistol, 0 },
	{ g_parse_plasma_rifle_glyph_name, _text_glyph_plasma_rifle, 0 },
	{ g_parse_plasma_sword_glyph_name, _text_glyph_plasma_sword, 0 },
	{ g_parse_rocket_launcher_glyph_name, _text_glyph_rocket_launcher, 0 },
	{ g_parse_shotgun_glyph_name, _text_glyph_shotgun, 0 },
	{ g_parse_smg_glyph_name, _text_glyph_smg, 0 },
	{ g_parse_silenced_smg_glyph_name, _text_glyph_silenced_smg, 0 },
	{ g_parse_sniper_glyph_name, _text_glyph_sniper, 0 },
	{ g_parse_beam_rifle_glyph_name, _text_glyph_beam_rifle, 0 },
	{ g_parse_disintegrator_glyph_name, _text_glyph_disintegrator, 0 },
	{ g_parse_sentinel_beam_glyph_name, _text_glyph_sentinel_beam, 0 },
	{ g_parse_sentinel_needle_glyph_name, _text_glyph_sentinel_needle, 0 },
	{ g_parse_sentinel_grenade_glyph_name, _text_glyph_sentinel_grenade, 0 },
	{ g_parse_sentinel_charge_glyph_name, _text_glyph_sentinel_charge, 0 },
	{ g_parse_brute_rifle_glyph_name, _text_glyph_brute_rifle, 0 },
	{ g_parse_hud_quantity_token, _text_token_hud_quantity, parse_hud_quantity },
	{ g_parse_hud_betraying_player_token, _text_token_hud_betraying_player, parse_hud_betraying_player },
	{ g_parse_round_time_left_token, _text_token_round_time_left, parse_ge_round_time_left },
	{ g_parse_target_gamertag_token, _text_token_target_gamertag, parse_target_player_gamertag },
	{ g_parse_game_player_count_token, _text_token_game_player_count, parse_game_player_count },
	{ g_parse_coop_level_name_token, _text_token_coop_level_name, parse_coop_level_name },
	{ g_parse_coop_level_description_token, _text_token_coop_level_description, parse_coop_level_description },
	{ g_parse_coop_difficulty_token, _text_token_coop_difficulty, parse_coop_difficulty },
	{ g_parse_scoreboard_player_score_token, _text_token_scoreboard_player_score, parse_hud_scoreboard },
	{ g_parse_scoreboard_other_score_token, _text_token_scoreboard_other_score, parse_hud_scoreboard },
	{ g_parse_scoreboard_variant_name_token, _text_token_scoreboard_variant_name, parse_hud_scoreboard },
	{ g_parse_scoreboard_time_left_token, _text_token_scoreboard_time_left, parse_hud_scoreboard },
	{ g_parse_edited_profile_name_token, _text_token_edited_profile_name, parse_player_profile_name },
	{ g_parse_player_profile_blocks_token, _text_token_player_profile_blocks, parse_blocks },
	{ g_parse_game_variant_blocks_token, _text_token_game_variant_blocks, parse_blocks },
	{ g_parse_playlist_blocks_token, _text_token_playlist_blocks, parse_blocks },
	{ g_parse_saved_film_blocks_token, _text_token_saved_film_blocks, parse_blocks },
	{ g_parse_target_clan_name_token, _text_token_target_clan_name, parse_target_player_clan_name },
	{ g_parse_target_game_title_token, _text_token_target_game_title, parse_target_player_game_title_name },
	{ g_parse_target_clan_level_token, _text_token_target_clan_level, parse_target_player_clan_level },
	{ g_parse_driver_clan_level_token, _text_token_driver_clan_level, parse_live_ui_driver_clan_level },
	{ g_parse_hour_12_token, _text_token_hour_12, parse_hour },
	{ g_parse_hour_24_token, _text_token_hour_24, parse_hour },
	{ g_parse_minute_token, _text_token_minute, parse_minute },
	{ g_parse_day_token, _text_token_day, parse_day },
	{ g_parse_month_token, _text_token_month, parse_month },
	{ g_parse_year_token, _text_token_year, parse_year },
	{ g_parse_saved_game_size_token, _text_token_saved_game_size, parse_blocks },
	{ g_parse_minimum_storage_blocks_token, _text_token_minimum_storage_blocks, parse_blocks },
	{ g_parse_jump_binding_token, _text_token_jump_binding, parse_button },
	{ g_parse_switch_grenade_binding_token, _text_token_switch_grenade_binding, parse_button },
	{ g_parse_action_reload_binding_token, _text_token_action_reload_binding, parse_button },
	{ g_parse_switch_weapon_binding_token, _text_token_switch_weapon_binding, parse_button },
	{ g_parse_melee_attack_binding_token, _text_token_melee_attack_binding, parse_button },
	{ g_parse_flashlight_binding_token, _text_token_flashlight_binding, parse_button },
	{ g_parse_throw_grenade_binding_token, _text_token_throw_grenade_binding, parse_button },
	{ g_parse_fire_binding_token, _text_token_fire_binding, parse_button },
	{ g_parse_start_binding_token, _text_token_start_binding, parse_button },
	{ g_parse_back_binding_token, _text_token_back_binding, parse_button },
	{ g_parse_crouch_binding_token, _text_token_crouch_binding, parse_button },
	{ g_parse_scope_zoom_binding_token, _text_token_scope_zoom_binding, parse_button },
	{ g_parse_lean_left_binding_token, _text_token_lean_left_binding, parse_button },
	{ g_parse_lean_right_binding_token, _text_token_lean_right_binding, parse_button },
	{ g_parse_accept_binding_token, _text_token_accept_binding, parse_button },
	{ g_parse_cancel_binding_token, _text_token_cancel_binding, parse_button },
	{ g_parse_move_stick_token, _text_token_move_stick, parse_stick },
	{ g_parse_look_stick_token, _text_token_look_stick, parse_stick },
	{ g_parse_animated_left_thumbstick_token, _text_token_animated_left_thumbstick, parse_animating_thumbstick },
	{ g_parse_animated_right_thumbstick_token, _text_token_animated_right_thumbstick, parse_animating_thumbstick },
	{ g_parse_matchmaking_countdown_token, _text_token_matchmaking_countdown, parse_matchmaking_countdown },
	{ g_parse_new_content_token, _text_token_new_content, parse_new_content },
	{ g_parse_map_load_percent_token, _text_token_map_load_percent, parse_map_load_percent },
	{ g_parse_dual_fire_binding_token, _text_token_dual_fire_binding, parse_button }
};

/* Expands special characters and converts emoticons to glyphs in place. A replacement that would leave no
   room for the terminator is skipped. The scan always advances one character, so it checks
   inserted text after its first character and skips the next character after an empty replacement.
   Moving the text behind an emoticon reads past the terminator, by one word for an emoticon of two characters
   and by two words for one of three. */
// @retail 0x22d2ee
void parse_text_substitutions(word *string, long maximum_length)
{
	word *character = string;
	long length = wcslen(string);

	while (*character)
	{
		word replacement[k_parse_buffer_length];
		long matched_length;
		long c = *character;
		long i;

		replacement[0] = 0;
		matched_length = 0;
		// Only special characters with a procedure expand into text.
		if (c >= k_first_private_use_character && c <= k_last_private_use_character)
		{
			for (i = 0; i < NUMBEROF(g_ui_text_substitutions_table); i++)
			{
				if (c == g_ui_text_substitutions_table[i].character)
				{
					if (g_ui_text_substitutions_table[i].proc)
					{
						replacement[0] = 0;
						g_ui_text_substitutions_table[i].proc(c, replacement);
						matched_length = 1;
						goto replace;
					}
					break;
				}
			}
		}
		// A face typed with or without a nose becomes one glyph.
		for (i = 0; i < NUMBEROF(g_parse_emoticon_table); i++)
		{
			long text_length = wcslen(g_parse_emoticon_table[i].text);
			wchar_t const *text = g_parse_emoticon_table[i].text;

			if (!wcsncmp(text, character, text_length))
			{
				word glyph[2];

				glyph[0] = (word)g_parse_emoticon_table[i].character;
				glyph[1] = 0;
				wcsncpy(replacement, glyph, k_parse_buffer_length - 1);
				replacement[k_parse_buffer_length - 1] = 0;
				matched_length = text_length;
			}
		}
replace:
		{
			long replacement_length = wcslen(replacement);

			// The rest of the text shifts to fit the replacement.
			if (replacement_length - matched_length + length < maximum_length)
			{
				memmove(character + replacement_length, character + matched_length,
					(length - (character - string)) * sizeof(word));
				memcpy(character, replacement, replacement_length * sizeof(word));
				string[replacement_length - matched_length + length] = 0;
				length = replacement_length - matched_length + length;
			}
		}
		character++;
	}
}

/* Copies up to 255 characters, expands the copy and writes it back over the original string.
   Any remaining input is lost. The destination needs room for 256 characters including the final zero. */
// @retail 0x22d2b7
void parse_text(word *string)
{
	word buffer[k_parse_buffer_length];

	unicode_string_copy(buffer, string, k_parse_buffer_length);
	parse_text_substitutions(buffer, k_parse_buffer_length);
	parse_copy(string, buffer);
}
