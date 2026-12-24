// @flags /O1 /Oi /arch:SSE /Gr
/* Expands special characters in screen text. The private use range (0xe000 to 0xf8ff) includes glyphs
   such as controller buttons and codes for values such as the map name, game type, gamertag and time.
   Emoticons in a text become glyphs too. */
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

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

enum
{
	k_parse_buffer_length = 0x100
};

struct s_name_buffer;
void name_buffer_set(s_name_buffer *buffer, const wchar_t *name);
void unicode_string_copy(word *destination, const word *source, long maximum_count);
void ascii_string_to_unicode(const char *source, word *destination, long maximum_count);
word *unicode_string_format(word *buffer, const word *format, ...);
void ui_definition_get_string(long string_handle, word *buffer);
void localized_text_copy(long tag_index, long string_handle, word *buffer);
bool unicode_character_is_private_use(word c);

byte *network_session_interface_get_data_4db0(void);
long network_session_interface_get_value_49c8(void);
long network_session_interface_find_player_49b8(void);
short network_session_interface_get_value_5dd0(void);
bool network_session_interface_get_unknown64(byte *data, long *unknown84, long *unknown88, long *unknown8c);
long network_session_manager_get_value49ac(void);

bool game_variant_get_name(long index, word *name);
bool game_variant_get_description(long index, word *description);

bool session_lobby_get_map(long *a, long *b);
long session_lobby_get_mode(void);
long session_party_player_count(void);
long session_match_player_count(void);
byte *session_party_get_player_properties(long player_index);
bool session_lobby_is_starting(void);
long session_lobby_countdown_seconds(void);
short session_party_get_leader(void);

struct s_entry_a;
struct s_entry_b;
struct s_entry_c;
s_entry_a *window_manager_get_campaign_map();
s_entry_b *level_find_campaign_definition(long key);
s_entry_c *level_find_multiplayer_map(long key);

struct s_localized_name;
struct s_localized_description;
struct s_localized_short_name;
wchar_t *localized_name_get(s_localized_name *definition);
wchar_t *localized_description_get(s_localized_description *definition);
wchar_t *localized_short_name_get(s_localized_short_name *definition);

struct s_player_profile
{
	dword data[0x78];
};

struct s_player_slot_blockb82;
void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);
void player_slot_get_online_user(long player, dword *out);
bool player_slot_get_online_status(long index, s_player_slot_blockb82 *block);

struct s_window_manager_text;
void window_manager_get_target_player(s_window_manager_target_player *settings);
const char *window_manager_get_target_gamertag(s_window_manager_text *text);
void window_manager_get_target_clan(s_window_manager_754 *a, s_window_manager_df6 *b);
long player_get_index(long local_player_index);

long saved_film_size_in_blocks();
long minimal_storage_size_in_blocks();
long saved_game_file_type_size_in_blocks(long type);
real __stdcall map_load_get_progress(byte *map_name, long mode, long type = 0);
struct s_name_buffer;
void new_hud_get_score_text(long string_handle, s_name_buffer *buffer);
void game_engine_get_clock_text(long string_handle, word *buffer, long maximum_count);
struct s_friend_request;
bool friend_request_get(s_friend_request *request);
void friends_lists_get_user(XUID const *xuid, bool *on_friends_list, bool *is_player, dword *flags, DWORD *title_id, bool *in_session, XONLINE_FRIEND *friend_record);
void title_name_get(wchar_t *name, long name_length, dword title_id);

struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_new_hud_state;

/* These fields supply values for HUD text. */
struct s_game_engine_globals_view
{
	byte unknown000[0x1b0];
	long hud_quantity;
	byte unknown1b4[4];
	long betraying_player;
	void *scoreboard;
};

/* Each controller has 0x1c bytes of settings. The 16 entries in buttons follow the actions from jump
   through cancel in the table below. Values 0 to 3 mean A, B, X and Y, 4 and 5 black and white, 6 and 7
   the left and right triggers, 8 to 11 the directional pad, 12 and 13 start and back, and 14 and 15
   presses of the left and right sticks. */
struct s_button_layout
{
	byte unknown00[8];
	byte buttons[0x10];
	short stick_layout;
	byte unknown1a[2];
};

/* The first four records hold the controller settings. */
extern byte g_input_gamepad_globals[];

/* Each 0x21c-byte player record identifies the input user whose controller settings apply. */
struct s_player_view
{
	byte unknown000[0x24];
	long input_user;
	byte unknown028[0x21c - 0x28];
};

/* What the texts showed last. Some special characters show it again when the session has no value to give. */
wchar_t g_parse_last_map_name[k_parse_buffer_length];
/* The name of the game type follows the name of the variant, and parse_gametype writes to it as the end of
   the variant's name. The PC version therefore keeps both in one array. The original's code needs two
   variables. */
#if GAME_BUILD
wchar_t g_parse_last_variant_name[2 * k_parse_buffer_length];
#define g_parse_last_gametype_name (g_parse_last_variant_name + k_parse_buffer_length)
#else
wchar_t g_parse_last_variant_name[k_parse_buffer_length];
wchar_t g_parse_last_gametype_name[k_parse_buffer_length];
#endif
wchar_t g_parse_last_leader_name[k_parse_buffer_length];
long g_parse_last_hopper_index;
long g_parse_last_player_count;
long g_parse_last_protocol_name_id;
extern bool g_online_offering_has_unseen_downloads;

#if !GAME_BUILD // The PC version keeps this in the window manager (globals.h).
extern dword g_window_manager_time_ms;
#endif

/* Writes the text for a special character into buffer, which has room for 256 characters. string_handle is
   the character itself, so that one procedure can serve several of them. */
typedef void (__stdcall *text_parse_proc)(long string_handle, word *buffer);

/* Each entry pairs a name and character code with a procedure that supplies text. Glyphs need none. */
struct s_text_parse_entry
{
	const wchar_t *name;
	long character;
	text_parse_proc proc;
};

struct s_emoticon
{
	const wchar_t *text;
	long character;
};

/* Falls back to the variant being edited when the session has none. */
static inline s_game_variant *get_game_variant()
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_data_4db0();

	if (!variant)
	{
		variant = &g_window_manager.edited_variant;
	}
	return variant;
}

static inline void parse_copy(word *buffer, const wchar_t *string)
{
	name_buffer_set((s_name_buffer *)buffer, string);
}

/* Turns the private use characters among the first count characters of a string into boxes. */
// @retail 0x22d28d
void parse_replace_missing_characters(word *string, long count)
{
	while (count > 0 && *string)
	{
		if (unicode_character_is_private_use(*string))
		{
			*string = 0x25a1;
		}
		string++;
		count--;
	}
}

/* The name of the session's map, which is a campaign level or a multiplayer map. Without one it is the
   campaign level chosen last in the menus, or else the name shown last. */
// @retail 0x22d5a7
void __stdcall parse_mapname(long string_handle, word *buffer)
{
	long campaign_id;
	long map_id;
	const wchar_t *name;

	if (session_lobby_get_map(&campaign_id, &map_id))
	{
		if (campaign_id != NONE)
		{
			s_entry_b *level = level_find_campaign_definition(map_id);

			if (!level)
			{
				goto fallback;
			}
			name = localized_name_get((s_localized_name *)level);
		}
		else
		{
			s_entry_c *map = level_find_multiplayer_map(map_id);

			if (!map)
			{
				goto fallback;
			}
			name = localized_short_name_get((s_localized_short_name *)map);
		}
		if (name)
		{
			goto copy;
		}
	}
fallback:
	if (g_window_manager.campaign_id == NONE || g_window_manager.campaign_map_id == NONE)
	{
		goto done;
	}
	{
		s_entry_b *level = level_find_campaign_definition(g_window_manager.campaign_map_id);

		if (!level)
		{
			goto done;
		}
		name = localized_name_get((s_localized_name *)level);
		if (!name)
		{
			goto done;
		}
	}
copy:
	parse_copy((word *)g_parse_last_map_name, name);
done:
	parse_copy(buffer, g_parse_last_map_name);
}

/* The game type of the session's variant or of the variant being edited. The numbers of engine_type are 1
   capture the flag, 2 slayer, 3 oddball, 4 king of the hill, 7 juggernaut, 8 territories and 9 assault. */
// @retail 0x22d456
void __stdcall parse_gametype(long string_handle, word *buffer)
{
	s_ui_globals_definition *globals = ui_definition_get();

	if (globals)
	{
		s_game_variant *variant = (s_game_variant *)network_session_interface_get_data_4db0();
		long tag_index = *(long *)((byte *)globals + 0x14c);
		if (!variant)
			variant = &g_window_manager.edited_variant;
		long name_id;

		switch (variant->engine_type)
		{
		case 0:
			name_id = 0x800010b;
			break;
		case 1:
			name_id = 0x1000010d;
			break;
		case 9:
			name_id = 0x700010e;
			break;
		case 2:
			name_id = 0x600010f;
			break;
		case 3:
			name_id = 0x7000110;
			break;
		case 4:
			name_id = 0x10000111;
			break;
		case 7:
			name_id = 0xa000113;
			break;
		case 8:
			name_id = 0xb000115;
			break;
		default:
			goto done;
		}
		localized_text_copy(tag_index, name_id, (word *)&g_parse_last_variant_name[k_parse_buffer_length]);
	}
done:
	parse_copy(buffer, g_parse_last_gametype_name);
}

// @retail 0x22d503
void __stdcall parse_variant(long string_handle, word *buffer)
{
	parse_copy((word *)g_parse_last_variant_name, get_game_variant()->name);
	parse_copy(buffer, g_parse_last_variant_name);
}

/* The name of the session's matchmaking hopper, or of the last one it had. */
// @retail 0x22d52e
void __stdcall parse_hopper_name(long string_handle, word *buffer)
{
	word name[0x10];
	long hopper = network_session_interface_get_value_49c8();

	if (hopper != NONE)
	{
		g_parse_last_hopper_index = hopper;
	}
	if (game_variant_get_name(g_parse_last_hopper_index, name))
	{
		parse_copy(buffer, name);
	}
}

/* The description of the same hopper as in parse_hopper_name. */
// @retail 0x22d566
void __stdcall parse_hopper_description(long string_handle, word *buffer)
{
	word description[0x80];
	long hopper = network_session_interface_get_value_49c8();

	if (hopper != NONE)
	{
		g_parse_last_hopper_index = hopper;
	}
	if (game_variant_get_description(g_parse_last_hopper_index, description))
	{
		parse_copy(buffer, description);
	}
}

/* Whether the motion sensor is on. The volatile parameter here and in the next function matches the
   original's code. */
// @retail 0x22d62b
void __stdcall parse_motion_sensor_enabled(long string_handle, word *volatile buffer)
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_data_4db0();
	word *output = buffer;

	if (variant && TEST_FIELD_BIT(variant->motion_sensor_enabled))
	{
		ui_definition_get_string(0x2000181, output);
	}
	else
	{
		ui_definition_get_string(0x3000182, output);
	}
}

// @retail 0x22d655
void __stdcall parse_teams_enabled(long string_handle, word *volatile buffer)
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_data_4db0();
	word *output = buffer;

	if (variant && TEST_FIELD_BIT(variant->teams_enabled))
	{
		ui_definition_get_string(0x7000183, output);
	}
	else
	{
		ui_definition_get_string(0x8000184, output);
	}
}

/* The vehicle set and build number leave the replacement empty. */
// @retail 0x22d82c
void __stdcall parse_nothing(long string_handle, word *buffer)
{
}

/* The weapon set always uses the same text as the second difficulty. */
// @retail 0x22d67c
void __stdcall parse_weapon_set(long string_handle, word *buffer)
{
	ui_definition_get_string(0x60000b8, buffer);
}

/* The profile name of one of the four local players or, for any other character, of the profile being edited.
   string_handle is reused for the profile's index, which is not needed. */
// @retail 0x22d68f
void __stdcall parse_player_profile_name(long string_handle, word *buffer)
{
	s_player_profile profile;
	long player;

	switch (string_handle)
	{
	default:
		player = NONE;
		break;
	case 0xe40f:
		player = 0;
		break;
	case 0xe410:
		player = 1;
		break;
	case 0xe411:
		player = 2;
		break;
	case 0xe412:
		player = 3;
		break;
	}
	if (player == NONE)
	{
		parse_copy(buffer, (wchar_t *)g_window_manager.profile_edit.settings.name);
		return;
	}
	player_slot_get_profile(player, &profile, &string_handle);
	parse_copy(buffer, (wchar_t *)&profile.data[2]);
}

/* Codes 0xe429 through 0xe42c select the four local gamertags. Other codes also select player four. */
// @retail 0x22d6ee
void __stdcall parse_player_gamertag(long string_handle, word *buffer)
{
	dword identity[0x1c];
	long player;

	switch (string_handle)
	{
	case 0xe429:
		player = 0;
		break;
	case 0xe42a:
		player = 1;
		break;
	case 0xe42b:
		player = 2;
		break;
	default:
		player = 3;
		break;
	}
	player_slot_get_online_user(player, identity);
	ascii_string_to_unicode((const char *)&identity[3], buffer, k_parse_buffer_length);
}

/* The minutes and seconds until the lobby's game starts. */
// @retail 0x22d730
void __stdcall parse_countdown(long string_handle, word *buffer)
{
	if (session_lobby_is_starting())
	{
		long seconds = session_lobby_countdown_seconds();
		long minutes = seconds / 60;

		unicode_string_format(buffer, (const word *)L"%d:%02d", minutes, seconds - minutes * 60);
	}
	else
	{
		parse_copy(buffer, L"-:--");
	}
}

/* The seconds until a matchmaking game starts. */
// @retail 0x22d775
void __stdcall parse_matchmaking_countdown(long string_handle, word *buffer)
{
	long seconds = network_session_manager_get_value49ac();

	if (seconds != NONE)
	{
		unicode_string_format(buffer, (const word *)L":%02d", seconds);
	}
	else
	{
		parse_copy(buffer, L":--");
	}
}

/* Shows the new content glyph while there are unseen downloads. */
// @retail 0x22d7a1
void __stdcall parse_new_content(long string_handle, word *buffer)
{
	if (g_online_offering_has_unseen_downloads)
	{
		unicode_string_format(buffer, (const word *)L"%c", 0xe007);
	}
	else
	{
		buffer[0] = 0;
	}
}

/* How much of the chosen campaign level's map has been copied, in percent. */
// @retail 0x22d7ce
void __stdcall parse_map_load_percent(long string_handle, word *buffer)
{
	real progress = 0.0f;
	byte *entry = (byte *)window_manager_get_campaign_map();

	if (entry)
	{
		progress = map_load_get_progress(entry + 8, 0);
	}
	unicode_string_format(buffer, (const word *)L"%d", (long)(progress * 100.0f));
}

/* Shows the last player to delay the countdown if the party still has that player's details. */
// @retail 0x22d80b
void __stdcall parse_name_of_last_person_to_delay_countdown(long string_handle, word *buffer)
{
	long player_index = network_session_interface_find_player_49b8();

	if (player_index != NONE)
	{
		byte *player = session_party_get_player_properties(player_index);

		if (player)
		{
			parse_copy(buffer, (wchar_t *)player);
		}
	}
}

/* The name of the party's leader, or the one shown last. */
// @retail 0x22d82f
void __stdcall parse_leader(long string_handle, word *buffer)
{
	long player_index = session_party_get_leader();

	if (player_index != NONE)
	{
		byte *player = session_party_get_player_properties(player_index);

		if (player)
		{
			parse_copy((word *)g_parse_last_leader_name, (wchar_t *)player);
		}
	}
	parse_copy(buffer, g_parse_last_leader_name);
}

/* The results of the network test: probes sent and received, round trip times, bandwidths divided by 1024,
   the number of machines it allows and the type of address translation. Without results all of them are 0. */
// @retail 0x22d85f
void __stdcall parse_qos(long string_handle, word *buffer)
{
	struct
	{
		long probes_sent;
		long probes_received;
		long rtt_minimum;
		long rtt_median;
		long bandwidth_up;
		long bandwidth_down;
		byte unknown18[8];
	} qos;
	long estimated_bandwidth;
	long maximum_machines;
	long nat_type;
	long value = 0;
	real kilobits;

	if (network_session_interface_get_unknown64((byte *)&qos, &nat_type, &estimated_bandwidth, &maximum_machines))
	{
		switch (string_handle)
		{
		case 0xe417:
			value = qos.probes_sent;
			break;
		case 0xe418:
			value = qos.probes_received;
			break;
		case 0xe419:
			value = qos.rtt_minimum;
			break;
		case 0xe41a:
			value = qos.rtt_median;
			break;
		case 0xe41b:
			kilobits = (real)qos.bandwidth_down * (1.0f / 1024.0f);
			goto print_real;
		case 0xe41c:
			kilobits = (real)qos.bandwidth_up * (1.0f / 1024.0f);
			goto print_real;
		case 0xe41d:
			value = maximum_machines;
			break;
		case 0xe41e:
			value = nat_type;
			break;
		case 0xe432:
			value = (long)((real)estimated_bandwidth * (1.0f / 1024.0f));
			break;
		}
	}
	unicode_string_format(buffer, (const word *)L"%d", value);
	return;

print_real:
	if (kilobits != 0.0f)
	{
		unicode_string_format(buffer, (const word *)L"%.1f", (double)kilobits);
		return;
	}
	unicode_string_format(buffer, (const word *)L"%d", value);
}

/* The kind of network and game of the lobby (session_lobby_get_mode), or the one shown last. */
// @retail 0x22d93b
void __stdcall parse_active_multiplayer_protocol(long string_handle, word *buffer)
{
	long name_id;
	switch (session_lobby_get_mode())
	{
	case 0:
		name_id = 0x100005be;
		break;
	case 1:
		name_id = 0x120005c0;
		break;
	case 2:
		name_id = 0x100005c1;
		break;
	case 3:
		name_id = 0x120005c3;
		break;
	case 4:
		name_id = 0x90005c4;
		break;
	case 5:
		name_id = 0xb0005c6;
		break;
	case 6:
		name_id = 0xe0005c8;
		break;
	default:
		goto unchanged;
	}
	g_parse_last_protocol_name_id = name_id;
unchanged:
	ui_definition_get_string(g_parse_last_protocol_name_id, buffer);
}

/* The gamertag of the user who opened the online menu. */
// @retail 0x22d99e
void __stdcall parse_live_ui_driver_gamertag(long string_handle, word *buffer)
{
#if GAME_BUILD
	/* The original's code has the address of the gamertag as a number, which is right only in the original's
	   memory. The PC version names the field. */
	ascii_string_to_unicode((const char *)&g_window_manager.online_menu_user.data[3], buffer, k_parse_buffer_length);
#else
	ascii_string_to_unicode((const char *)0x54e438, buffer, k_parse_buffer_length);
#endif
}

/* The name of the clan of the user who opened the online menu. */
// @retail 0x22d9b4
void __stdcall parse_live_ui_driver_clan_name(long string_handle, word *buffer)
{
	byte clan[0x6a4];

	if (friend_request_get((s_friend_request *)clan))
	{
		parse_copy(buffer, (wchar_t *)&clan[0xc]);
	}
}

// @retail 0x22d9e0
void __stdcall parse_hud_quantity(long string_handle, word *buffer)
{
	long quantity = 0;

	if (string_handle == 0xe422)
	{
		quantity = ((s_game_engine_globals_view *)g_new_hud_state)->hud_quantity;
	}
	unicode_string_format(buffer, (const word *)L"%d", quantity);
}

/* The name of the player who betrayed the one whose hud is drawn, or ?? without one. */
// @retail 0x22da0d
void __stdcall parse_hud_betraying_player(long string_handle, word *buffer)
{
	long player_index = NONE;

	if (string_handle == 0xe458)
	{
		player_index = ((s_game_engine_globals_view *)g_new_hud_state)->betraying_player;
	}
	unicode_string_format(buffer, (const word *)L"??");
	if (player_index != NONE)
	{
		byte *player = record_pool_lookup(g_player_records, player_index);

		if (player)
		{
			unicode_string_format(buffer, (const word *)L"%s", player + 0x44);
		}
	}
}

/* Shows the player's score, the rival's score, the variant name or the clock as on the HUD. */
// @retail 0x22da65
void __stdcall parse_hud_scoreboard(long string_handle, word *buffer)
{
	new_hud_get_score_text(string_handle, (s_name_buffer *)buffer);
}

/* The round clock, in multiplayer games only (state 2). */
// @retail 0x22da75
void __stdcall parse_ge_round_time_left(long string_handle, word *buffer)
{
	word time[0x14];

	if (g_current_game_options->state == 2)
	{
		game_engine_get_clock_text(string_handle, time, NUMBEROF(time));
		parse_copy(buffer, time);
	}
}

/* The gamertag of the player that the online screens act on, the target player. */
// @retail 0x22daa5
void __stdcall parse_target_player_gamertag(long string_handle, word *buffer)
{
	s_window_manager_target_player settings;
	const char *gamertag;

	window_manager_get_target_player(&settings);
	gamertag = window_manager_get_target_gamertag((s_window_manager_text *)&settings);
	if (gamertag)
	{
		ascii_string_to_unicode(gamertag, buffer, k_parse_buffer_length);
	}
}

/* Shows the larger of the party and match counts, capped at 16. A nonpositive count leaves the
   last positive count on screen, or 0 if there has been none. */
// @retail 0x22dad1
void __stdcall parse_game_player_count(long string_handle, word *buffer)
{
	long names[0x11];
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
	count = (session_party_player_count() > session_match_player_count()) ? session_party_player_count() : session_match_player_count();
	if (count >= 0)
	{
		if (count > 0x10)
		{
			count = 0x10;
		}
		if (count)
		{
			g_parse_last_player_count = count;
		}
	}
	ui_definition_get_string(names[g_parse_last_player_count], buffer);
}

/* The name of the campaign level that the session is set to. */
// @retail 0x22db96
void __stdcall parse_coop_level_name(long string_handle, word *buffer)
{
	long campaign_id = NONE;
	long map_id = NONE;

	buffer[0] = 0;
	session_lobby_get_map(&campaign_id, &map_id);
	if (campaign_id != NONE && map_id != NONE)
	{
		s_entry_b *level = level_find_campaign_definition(map_id);

		if (level)
		{
			parse_copy(buffer, localized_name_get((s_localized_name *)level));
		}
	}
}

/* The description of the campaign level that the session is set to. */
// @retail 0x22dbe0
void __stdcall parse_coop_level_description(long string_handle, word *buffer)
{
	long campaign_id = NONE;
	long map_id = NONE;

	buffer[0] = 0;
	session_lobby_get_map(&campaign_id, &map_id);
	if (campaign_id != NONE && map_id != NONE)
	{
		s_entry_b *level = level_find_campaign_definition(map_id);

		if (level)
		{
			parse_copy(buffer, localized_description_get((s_localized_description *)level));
		}
	}
}

/* The difficulty of the session's campaign game. A session without one shows the second difficulty. */
// @retail 0x22dc2a
void __stdcall parse_coop_difficulty(long string_handle, word *buffer)
{
	long name_id;

	switch (network_session_interface_get_value_5dd0())
	{
	case 0:
		name_id = 0x400028e;
		break;
	case 1:
		name_id = 0x60000b8;
		break;
	case 2:
		name_id = 0x600028f;
		break;
	case 3:
		name_id = 0x9000290;
		break;
	default:
		name_id = 0x60000b8;
		break;
	}
	ui_definition_get_string(name_id, buffer);
}

/* The size of a saved game file, or of all that the game needs, in storage blocks. The entry
   saved_film_blocks (0xe436) shows a fixed number; the size of a film belongs to saved_game_size (0xe444). A
   playlist (0xe435) has no case here and shows 0. */
// @retail 0x22dc68
void __stdcall parse_blocks(long string_handle, word *buffer)
{
	long blocks = 0;

	switch (string_handle)
	{
	case 0xe433:
		blocks = saved_game_file_type_size_in_blocks(0);
		break;
	case 0xe434:
		blocks = saved_game_file_type_size_in_blocks(1);
		break;
	case 0xe436:
		blocks = 0x4a2b1e2;
		break;
	case 0xe444:
		blocks = saved_film_size_in_blocks();
		break;
	case 0xe445:
		blocks = minimal_storage_size_in_blocks();
		break;
	}
	unicode_string_format(buffer, (const word *)L"%d", blocks);
}

/* Each stick cycles through three glyphs every 500 milliseconds, changing at 166 and 333 milliseconds. */
// @retail 0x22e1ed
void __stdcall parse_animating_thumbstick(long string_handle, word *buffer)
{
	word character[2];
	dword phase = g_window_manager_time_ms % 500;

	if (phase < 0xa6)
	{
		switch (string_handle)
		{
		case 0xe459:
			character[0] = 0xe12c;
			break;
		case 0xe45a:
			character[0] = 0xe12f;
			break;
		default:
			character[0] = '?';
			break;
		}
	}
	else if (phase < 0x14d)
	{
		switch (string_handle)
		{
		case 0xe459:
			character[0] = 0xe12d;
			break;
		case 0xe45a:
			character[0] = 0xe130;
			break;
		default:
			character[0] = '?';
			break;
		}
	}
	else
	{
		switch (string_handle)
		{
		case 0xe459:
			character[0] = 0xe12e;
			break;
		case 0xe45a:
			character[0] = 0xe131;
			break;
		default:
			character[0] = '?';
			break;
		}
	}
	character[1] = 0;
	parse_copy(buffer, character);
}

/* Gives the physical button of an action. The action NONE fires the second weapon: its button is the left
   trigger if the right one fires the first weapon, and otherwise the right trigger. */
PRIVATE __forceinline long parse_button_resolve_binding(s_button_layout const *layout, char index)
{
	if (index != NONE)
		return layout->buttons[index];
	else if (layout->buttons[7] == 7)
		return 6;
	return 7;
}

/* The glyph of the button that does an action, in the settings of the player whose view is being drawn. A
   press of a stick shows as the stick in motion. The pointer to a pointer matches the original's code. */
// @retail 0x22dcbc
void __stdcall parse_button(long string_handle, word *buffer)
{
	long player_index = player_get_index(g_render_view_storage.view_context.local_user);
	char index;
	word character[2];

	switch (string_handle)
	{
	case 0xe446:
		index = 0;
		break;
	case 0xe447:
		index = 1;
		break;
	case 0xe448:
		index = 2;
		break;
	case 0xe449:
		index = 3;
		break;
	case 0xe44a:
		index = 4;
		break;
	case 0xe44b:
		index = 5;
		break;
	case 0xe44c:
		index = 6;
		break;
	case 0xe44d:
		index = 7;
		break;
	case 0xe44e:
		index = 8;
		break;
	case 0xe44f:
		index = 9;
		break;
	case 0xe450:
		index = 10;
		break;
	case 0xe451:
		index = 11;
		break;
	case 0xe452:
		index = 12;
		break;
	case 0xe453:
		index = 13;
		break;
	case 0xe454:
		index = 14;
		break;
	case 0xe455:
		index = 15;
		break;
	case 0xe45e:
		index = NONE;
		break;
	default:
		__assume(0);
	}
	if (player_index != NONE)
	{
		s_player_view *player = &((s_player_view *)g_player_records->data)[player_index & 0xffff];
		s_player_view *const *player_reference = &player;
		long input_user = (*player_reference)->input_user;

		if (input_user != NONE)
		{
			s_button_layout layout;
			long button = 7;
			word thumbstick[k_parse_buffer_length];

			thumbstick[0] = 0;
			character[1] = 0;
			layout = ((s_button_layout *)g_input_gamepad_globals)[input_user];
			character[0] = '?';
			button = parse_button_resolve_binding(&layout, index);
			switch (button)
			{
			case 0:
				character[0] = 0xe100;
				break;
			case 1:
				character[0] = 0xe101;
				break;
			case 2:
				character[0] = 0xe102;
				break;
			case 3:
				character[0] = 0xe103;
				break;
			case 4:
				character[0] = 0xe104;
				break;
			case 5:
				character[0] = 0xe105;
				break;
			case 6:
				character[0] = 0xe106;
				break;
			case 7:
				character[0] = 0xe107;
				break;
			case 8:
				character[0] = 0xe108;
				break;
			case 9:
				character[0] = 0xe109;
				break;
			case 10:
				character[0] = 0xe10a;
				break;
			case 11:
				character[0] = 0xe10b;
				break;
			case 12:
				character[0] = 0xe10c;
				break;
			case 13:
				character[0] = 0xe10d;
				break;
			case 14:
				parse_animating_thumbstick(0xe459, thumbstick);
				character[0] = thumbstick[0];
				break;
			case 15:
				parse_animating_thumbstick(0xe45a, thumbstick);
				character[0] = thumbstick[0];
				break;
			}
			parse_copy(buffer, character);
		}
	}
	else
	{
		unicode_string_format(buffer, (const word *)L"?");
	}
}

/* The glyph of the stick that moves (0xe456) or looks (0xe457). The layouts 1 and 3 swap the two sticks. */
// @retail 0x22df04
void __stdcall parse_stick(long string_handle, word *buffer)
{
	long player_index = player_get_index(g_render_view_storage.view_context.local_user);
	word character[4];

	memset(character, 0, sizeof(character));

	if (player_index != NONE)
	{
		s_player_view *player = &((s_player_view *)g_player_records->data)[player_index & 0xffff];
		s_player_view *const *player_reference = &player;
		long input_user = (*player_reference)->input_user;

		if (input_user != NONE)
		{
			s_button_layout layout = ((s_button_layout *)g_input_gamepad_globals)[input_user];

			if (string_handle == 0xe456)
			{
				switch (layout.stick_layout)
				{
				case 0:
					character[0] = 0xe110;
					break;
				case 1:
					character[0] = 0xe111;
					break;
				case 2:
					character[0] = 0xe110;
					break;
				case 3:
					character[0] = 0xe111;
					break;
				}
			}
			else if (string_handle == 0xe457)
			{
				switch (layout.stick_layout)
				{
				case 0:
					character[0] = 0xe111;
					break;
				case 1:
					character[0] = 0xe110;
					break;
				case 2:
					character[0] = 0xe111;
					break;
				case 3:
					character[0] = 0xe110;
					break;
				}
			}
		}
	}
	parse_copy(buffer, character);
}

#pragma pack(push, 4)
/* The window manager stores a 0x78-byte target record. Type 1 selects a player and 2 a friend. */
struct s_target_player
{
	long type;
	unsigned __int64 xuid;
	byte unknown0c[0x78 - 0xc];
};

/* The target player's 0x6a2-byte clan record has a zero xuid when there is no clan. */
#pragma pack(push, 2)
struct s_player_identity_view
{
	unsigned __int64 xuid;
	long unknown08;
	wchar_t team_display_name[0x34b];
};
#pragma pack(pop)

/* The first 0x92 bytes hold the player's clan membership. The rank ranges from 0 to 3. */
struct s_clan_view
{
	unsigned __int64 clan_id;
	byte unknown08[0x1c - 0x08];
	long level;
	byte unknown20[0x92 - 0x20];
};
#pragma pack(pop)

/* Shows the stored clan name only if both the selected player or friend and the clan have IDs. */
// @retail 0x22dfa9
void __stdcall parse_target_player_clan_name(long string_handle, word *buffer)
{
	s_target_player target;

	window_manager_get_target_player((s_window_manager_target_player *)&target);
	switch (target.type)
	{
	case 1:
		if (target.xuid) goto selected;
		return;
	case 2:
		if (target.xuid) goto selected;
		return;
	default:
		return;
	}
selected:
	{
		s_player_identity_view identity;
		s_window_manager_df6 clan;

		window_manager_get_target_clan((s_window_manager_754 *)&identity, (s_window_manager_df6 *)&clan);
		if (identity.xuid)
		{
			parse_copy(buffer, identity.team_display_name);
		}
	}
}

/* Looks up the game title for a selected player or friend with a nonzero ID and title ID. */
// @retail 0x22e001
void __stdcall parse_target_player_game_title_name(long string_handle, word *buffer)
{
	DWORD title_id;
	bool online;
	bool joinable;
	bool playing;
	dword state;
	{
		s_target_player target;
		window_manager_get_target_player((s_window_manager_target_player *)&target);
		switch (target.type)
		{
		case 1:
			if (target.xuid) goto selected;
			return;
		case 2:
			if (target.xuid) goto selected;
			return;
		default:
			return;
		}
selected:
		friends_lists_get_user((XUID const *)&target.xuid, &online, &joinable,
			&state, &title_id, &playing, 0);
	}
	if (title_id)
	{
		word title[0x40];
		title_name_get((wchar_t *)title, NUMBEROF(title), title_id);
		parse_copy(buffer, title);
	}
}

/* The target player's rank in the clan. */
// @retail 0x22e06c
void __stdcall parse_target_player_clan_level(long string_handle, word *buffer)
{
	s_player_identity_view identity;
	s_clan_view clan;
	long name_id = 0;

	window_manager_get_target_clan((s_window_manager_754 *)&identity, (s_window_manager_df6 *)&clan);
	if (identity.xuid && clan.clan_id)
	{
		switch (clan.level)
		{
		case 0:
			name_id = 0x40002c6;
			break;
		case 1:
			name_id = 0x60002c7;
			break;
		case 2:
			name_id = 0xd0002c8;
			break;
		case 3:
			name_id = 0x90002c9;
			break;
		}
	}
	ui_definition_get_string(name_id, buffer);
}

/* The rank in the clan of the user who opened the online menu. */
// @retail 0x22e0df
void __stdcall parse_live_ui_driver_clan_level(long string_handle, word *buffer)
{
	s_clan_view clan;
	long name_id = 0;

	if (player_slot_get_online_status(g_online_player_data.controller_index, (s_player_slot_blockb82 *)&clan) && clan.clan_id)
	{
		switch (clan.level)
		{
		case 0:
			name_id = 0x40002c6;
			break;
		case 1:
			name_id = 0x60002c7;
			break;
		case 2:
			name_id = 0xd0002c8;
			break;
		case 3:
			name_id = 0x90002c9;
			break;
		}
	}
	ui_definition_get_string(name_id, buffer);
}

/* The time and date here and below are those at which the online message on the screen was sent. The hour
   goes from 0 to 23, or for 0xe43e to 12; midnight is 0 there as well. */
// @retail 0x22e148
void __stdcall parse_hour(long string_handle, word *buffer)
{
	short hour = (*(SYSTEMTIME *)g_window_manager.message_local_time).wHour;
	short shown = hour;

	if (string_handle == 0xe43e && (word)hour > 12)
	{
		shown = hour - 12;
	}
	unicode_string_format(buffer, (const word *)L"%d", (word)shown);
}

// @retail 0x22e179
void __stdcall parse_minute(long string_handle, word *buffer)
{
	unicode_string_format(buffer, (const word *)L"%02d", (*(SYSTEMTIME *)g_window_manager.message_local_time).wMinute);
}

// @retail 0x22e196
void __stdcall parse_day(long string_handle, word *buffer)
{
	unicode_string_format(buffer, (const word *)L"%d", (*(SYSTEMTIME *)g_window_manager.message_local_time).wDay);
}

// @retail 0x22e1b3
void __stdcall parse_month(long string_handle, word *buffer)
{
	unicode_string_format(buffer, (const word *)L"%d", (*(SYSTEMTIME *)g_window_manager.message_local_time).wMonth);
}

// @retail 0x22e1d0
void __stdcall parse_year(long string_handle, word *buffer)
{
	unicode_string_format(buffer, (const word *)L"%d", (*(SYSTEMTIME *)g_window_manager.message_local_time).wYear);
}

/* Emoticons use ordinary symbols and the game's glyphs 0xe000, 0xe001, 0xe002 and 0xe004. */
const s_emoticon g_parse_emoticon_table[] =
{
	{ L":)", 0x263b },
	{ L":-)", 0x263b },
	{ L":o)", 0x263b },
	{ L":P", 0xe004 },
	{ L":-P", 0xe004 },
	{ L":oP", 0xe004 },
	{ L":(", 0x2639 },
	{ L":-(", 0x2639 },
	{ L":o(", 0x2639 },
	{ L":|", 0xe002 },
	{ L":-|", 0xe002 },
	{ L":o|", 0xe002 },
	{ L":D", 0xe001 },
	{ L":-D", 0xe001 },
	{ L":oD", 0xe001 },
	{ L";)", 0xe000 },
	{ L";-)", 0xe000 },
	{ L";o)", 0xe000 }
};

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
extern wchar_t const g_parse_qos_maximum_machines_token[] = L"qmaxm";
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

/* Characters without a substitution procedure stay in the text as glyphs. */
s_text_parse_entry g_ui_text_substitutions_table[] =
{
	{ g_parse_ampersand_name, 0x26, 0 },
	{ g_parse_a_button_glyph_name, 0xe100, 0 },
	{ g_parse_b_button_glyph_name, 0xe101, 0 },
	{ g_parse_x_button_glyph_name, 0xe102, 0 },
	{ g_parse_y_button_glyph_name, 0xe103, 0 },
	{ g_parse_black_button_glyph_name, 0xe104, 0 },
	{ g_parse_white_button_glyph_name, 0xe105, 0 },
	{ g_parse_left_trigger_glyph_name, 0xe106, 0 },
	{ g_parse_right_trigger_glyph_name, 0xe107, 0 },
	{ g_parse_dpad_up_glyph_name, 0xe108, 0 },
	{ g_parse_dpad_down_glyph_name, 0xe109, 0 },
	{ g_parse_dpad_left_glyph_name, 0xe10a, 0 },
	{ g_parse_dpad_right_glyph_name, 0xe10b, 0 },
	{ g_parse_start_button_glyph_name, 0xe10c, 0 },
	{ g_parse_back_button_glyph_name, 0xe10d, 0 },
	{ g_parse_left_thumb_glyph_name, 0xe10e, 0 },
	{ g_parse_right_thumb_glyph_name, 0xe10f, 0 },
	{ g_parse_left_stick_glyph_name, 0xe110, 0 },
	{ g_parse_right_stick_glyph_name, 0xe111, 0 },
	{ g_parse_map_name_token, 0xe408, parse_mapname },
	{ g_parse_game_type_token, 0xe409, parse_gametype },
	{ g_parse_variant_name_token, 0xe40a, parse_variant },
	{ g_parse_hopper_name_token, 0xe43a, parse_hopper_name },
	{ g_parse_hopper_description_token, 0xe43b, parse_hopper_description },
	{ g_parse_motion_sensor_enabled_token, 0xe40b, parse_motion_sensor_enabled },
	{ g_parse_teams_enabled_token, 0xe40c, parse_teams_enabled },
	{ g_parse_vehicle_set_token, 0xe40d, parse_nothing },
	{ g_parse_weapon_set_token, 0xe40e, parse_weapon_set },
	{ g_parse_player0_profile_name_token, 0xe40f, parse_player_profile_name },
	{ g_parse_player1_profile_name_token, 0xe410, parse_player_profile_name },
	{ g_parse_player2_profile_name_token, 0xe411, parse_player_profile_name },
	{ g_parse_player3_profile_name_token, 0xe412, parse_player_profile_name },
	{ g_parse_player0_gamertag_token, 0xe429, parse_player_gamertag },
	{ g_parse_player1_gamertag_token, 0xe42a, parse_player_gamertag },
	{ g_parse_player2_gamertag_token, 0xe42b, parse_player_gamertag },
	{ g_parse_player3_gamertag_token, 0xe42c, parse_player_gamertag },
	{ g_parse_lobby_countdown_token, 0xe413, parse_countdown },
	{ g_parse_countdown_delay_player_token, 0xe414, parse_name_of_last_person_to_delay_countdown },
	{ g_parse_build_number_token, 0xe415, parse_nothing },
	{ g_parse_party_leader_token, 0xe416, parse_leader },
	{ g_parse_qos_probes_sent_token, 0xe417, parse_qos },
	{ g_parse_qos_probes_received_token, 0xe418, parse_qos },
	{ g_parse_qos_minimum_rtt_token, 0xe419, parse_qos },
	{ g_parse_qos_median_rtt_token, 0xe41a, parse_qos },
	{ g_parse_qos_download_bandwidth_token, 0xe41b, parse_qos },
	{ g_parse_qos_upload_bandwidth_token, 0xe41c, parse_qos },
	{ g_parse_qos_maximum_machines_token, 0xe41d, parse_qos },
	{ g_parse_qos_estimated_bandwidth_token, 0xe432, parse_qos },
	{ g_parse_qos_nat_type_token, 0xe41e, parse_qos },
	{ g_parse_multiplayer_protocol_token, 0xe41f, parse_active_multiplayer_protocol },
	{ g_parse_driver_gamertag_token, 0xe420, parse_live_ui_driver_gamertag },
	{ g_parse_driver_clan_name_token, 0xe421, parse_live_ui_driver_clan_name },
	{ g_parse_battle_rifle_glyph_name, 0xe112, 0 },
	{ g_parse_bomb_glyph_name, 0xe113, 0 },
	{ g_parse_brute_shot_glyph_name, 0xe114, 0 },
	{ g_parse_carbine_glyph_name, 0xe115, 0 },
	{ g_parse_flag_glyph_name, 0xe116, 0 },
	{ g_parse_flak_cannon_glyph_name, 0xe117, 0 },
	{ g_parse_flamethrower_glyph_name, 0xe118, 0 },
	{ g_parse_fuel_rod_glyph_name, 0xe119, 0 },
	{ g_parse_magnum_glyph_name, 0xe11a, 0 },
	{ g_parse_needler_glyph_name, 0xe11b, 0 },
	{ g_parse_oddball_glyph_name, 0xe11c, 0 },
	{ g_parse_plasma_pistol_glyph_name, 0xe11d, 0 },
	{ g_parse_plasma_rifle_glyph_name, 0xe11e, 0 },
	{ g_parse_plasma_sword_glyph_name, 0xe11f, 0 },
	{ g_parse_rocket_launcher_glyph_name, 0xe120, 0 },
	{ g_parse_shotgun_glyph_name, 0xe121, 0 },
	{ g_parse_smg_glyph_name, 0xe122, 0 },
	{ g_parse_silenced_smg_glyph_name, 0xe12b, 0 },
	{ g_parse_sniper_glyph_name, 0xe123, 0 },
	{ g_parse_beam_rifle_glyph_name, 0xe124, 0 },
	{ g_parse_disintegrator_glyph_name, 0xe125, 0 },
	{ g_parse_sentinel_beam_glyph_name, 0xe126, 0 },
	{ g_parse_sentinel_needle_glyph_name, 0xe127, 0 },
	{ g_parse_sentinel_grenade_glyph_name, 0xe128, 0 },
	{ g_parse_sentinel_charge_glyph_name, 0xe129, 0 },
	{ g_parse_brute_rifle_glyph_name, 0xe12a, 0 },
	{ g_parse_hud_quantity_token, 0xe422, parse_hud_quantity },
	{ g_parse_hud_betraying_player_token, 0xe458, parse_hud_betraying_player },
	{ g_parse_round_time_left_token, 0xe423, parse_ge_round_time_left },
	{ g_parse_target_gamertag_token, 0xe424, parse_target_player_gamertag },
	{ g_parse_game_player_count_token, 0xe425, parse_game_player_count },
	{ g_parse_coop_level_name_token, 0xe426, parse_coop_level_name },
	{ g_parse_coop_level_description_token, 0xe427, parse_coop_level_description },
	{ g_parse_coop_difficulty_token, 0xe428, parse_coop_difficulty },
	{ g_parse_scoreboard_player_score_token, 0xe42d, parse_hud_scoreboard },
	{ g_parse_scoreboard_other_score_token, 0xe42e, parse_hud_scoreboard },
	{ g_parse_scoreboard_variant_name_token, 0xe42f, parse_hud_scoreboard },
	{ g_parse_scoreboard_time_left_token, 0xe430, parse_hud_scoreboard },
	{ g_parse_edited_profile_name_token, 0xe431, parse_player_profile_name },
	{ g_parse_player_profile_blocks_token, 0xe433, parse_blocks },
	{ g_parse_game_variant_blocks_token, 0xe434, parse_blocks },
	{ g_parse_playlist_blocks_token, 0xe435, parse_blocks },
	{ g_parse_saved_film_blocks_token, 0xe436, parse_blocks },
	{ g_parse_target_clan_name_token, 0xe437, parse_target_player_clan_name },
	{ g_parse_target_game_title_token, 0xe438, parse_target_player_game_title_name },
	{ g_parse_target_clan_level_token, 0xe43c, parse_target_player_clan_level },
	{ g_parse_driver_clan_level_token, 0xe43d, parse_live_ui_driver_clan_level },
	{ g_parse_hour_12_token, 0xe43e, parse_hour },
	{ g_parse_hour_24_token, 0xe43f, parse_hour },
	{ g_parse_minute_token, 0xe440, parse_minute },
	{ g_parse_day_token, 0xe441, parse_day },
	{ g_parse_month_token, 0xe442, parse_month },
	{ g_parse_year_token, 0xe443, parse_year },
	{ g_parse_saved_game_size_token, 0xe444, parse_blocks },
	{ g_parse_minimum_storage_blocks_token, 0xe445, parse_blocks },
	{ g_parse_jump_binding_token, 0xe446, parse_button },
	{ g_parse_switch_grenade_binding_token, 0xe447, parse_button },
	{ g_parse_action_reload_binding_token, 0xe448, parse_button },
	{ g_parse_switch_weapon_binding_token, 0xe449, parse_button },
	{ g_parse_melee_attack_binding_token, 0xe44a, parse_button },
	{ g_parse_flashlight_binding_token, 0xe44b, parse_button },
	{ g_parse_throw_grenade_binding_token, 0xe44c, parse_button },
	{ g_parse_fire_binding_token, 0xe44d, parse_button },
	{ g_parse_start_binding_token, 0xe44e, parse_button },
	{ g_parse_back_binding_token, 0xe44f, parse_button },
	{ g_parse_crouch_binding_token, 0xe450, parse_button },
	{ g_parse_scope_zoom_binding_token, 0xe451, parse_button },
	{ g_parse_lean_left_binding_token, 0xe452, parse_button },
	{ g_parse_lean_right_binding_token, 0xe453, parse_button },
	{ g_parse_accept_binding_token, 0xe454, parse_button },
	{ g_parse_cancel_binding_token, 0xe455, parse_button },
	{ g_parse_move_stick_token, 0xe456, parse_stick },
	{ g_parse_look_stick_token, 0xe457, parse_stick },
	{ g_parse_animated_left_thumbstick_token, 0xe459, parse_animating_thumbstick },
	{ g_parse_animated_right_thumbstick_token, 0xe45a, parse_animating_thumbstick },
	{ g_parse_matchmaking_countdown_token, 0xe45b, parse_matchmaking_countdown },
	{ g_parse_new_content_token, 0xe45c, parse_new_content },
	{ g_parse_map_load_percent_token, 0xe45d, parse_map_load_percent },
	{ g_parse_dual_fire_binding_token, 0xe45e, parse_button }
};

/* Expands special characters and converts emoticons to glyphs in place. If the new length would reach
   or exceed maximum_length, the original text stays. The scan always advances one character, so it
   checks inserted text after its first character and skips the next character after an empty replacement. */
// @retail 0x22d2ee
void parse_text_substitutions(word *string, long maximum_length)
{
	word *character = string;
	long length = wcslen(string);

	while (*character)
	{
		word replacement[k_parse_buffer_length];
		long replaced_length;
		long c = *character;
		long i;

		replacement[0] = 0;
		replaced_length = 0;
		if (c >= 0xe000 && c <= 0xf8ff)
		{
			for (i = 0; i < NUMBEROF(g_ui_text_substitutions_table); i++)
			{
				if (c == g_ui_text_substitutions_table[i].character)
				{
					if (g_ui_text_substitutions_table[i].proc)
					{
						replacement[0] = 0;
						g_ui_text_substitutions_table[i].proc(c, replacement);
						replaced_length = 1;
						goto replace;
					}
					break;
				}
			}
		}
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
				replaced_length = text_length;
			}
		}
replace:
		{
			long replacement_length = wcslen(replacement);

			if (replacement_length - replaced_length + length < maximum_length)
			{
				memmove(character + replacement_length, character + replaced_length, (length - (character - string)) * sizeof(word));
				memcpy(character, replacement, replacement_length * sizeof(word));
				string[replacement_length - replaced_length + length] = 0;
				length = replacement_length - replaced_length + length;
			}
		}
		character++;
	}
}

/* Expands the first 255 characters in place. The destination needs room for 256 including the zero. */
// @retail 0x22d2b7
void parse_text(word *string)
{
	word buffer[k_parse_buffer_length];

	unicode_string_copy(buffer, string, k_parse_buffer_length);
	parse_text_substitutions(buffer, k_parse_buffer_length);
	parse_copy(string, buffer);
}
