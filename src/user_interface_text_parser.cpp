// @flags /O1 /Oi /arch:SSE /Gr
#include "view_context_storage.h"
/* USER_INTERFACE_TEXT_PARSER.CPP: the user interface's text parser. A
   string's private use characters (0xe000..0xf8ff) are either glyphs (the
   controller buttons) or stand for a value the parser fills in: the map
   name, the game type, a player's gamertag, the time and so on. Emoticons
   become their glyphs too. */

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

/* ---- callees ---- */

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
void friends_lists_get_user(XUID const *xuid, bool *arg_a721be, bool *is_player, dword *flags, DWORD *title_id, bool *in_session, XONLINE_FRIEND *field_xb3bdcf);
void title_name_get(wchar_t *name, long name_length, dword title_id);

/* ---- data ---- */

struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_510c4c;

/* the game engine globals' views the hud strings read */
struct s_game_engine_globals_view
{
	byte unknown000[0x1b0];
	long hud_quantity;
	byte unknown1b4[4];
	long betraying_player;
	void *scoreboard;
};

/* a controller's button layout (0x1c bytes, by input user) */
struct s_button_layout
{
	byte unknown00[8];
	byte buttons[0x10];
	short stick_layout;
	byte unknown1a[2];
};

/* the input users' button layouts (player_input_lifecycle.cpp) */
extern byte g_51ea18[];

/* a player (0x21c bytes) */
struct s_player_view
{
	byte unknown000[0x24];
	long input_user;
	byte unknown028[0x21c - 0x28];
};

/* the strings the procedures keep (the session's last map, g_54e7c0 and
   g_54e7c4, is in window_channels.h) */
wchar_t g_55c2e4[k_parse_buffer_length];
/* the variant's name and, right behind it (0x55c6e4), the game type's: parse_gametype reaches the second
   as the end of the first, so the game build keeps them in one object. The checker's build needs two
   symbols: with one, the compiler keeps the address in a register and 0x22d456 no longer matches.
   verified at 0x22d456 */
#if GAME_BUILD
wchar_t g_55c4e4[2 * k_parse_buffer_length];
#define g_55c6e4 (g_55c4e4 + k_parse_buffer_length)
#else
wchar_t g_55c4e4[k_parse_buffer_length];
wchar_t g_55c6e4[k_parse_buffer_length];
#endif
wchar_t g_55c8e4[k_parse_buffer_length];
long g_55c2e0;
long g_55cae4;
long g_55cae8;
extern bool g_51055d;

/* the system time the clock strings show: the window manager's 16 bytes at +0x1236 (0x54e7ce) */

#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern dword g_54d5b8;
#endif

typedef void (__stdcall *text_parse_proc)(long string_handle, word *buffer);

/* a special character: its name, the character and what it stands for (no
   procedure for a glyph) */
struct s_text_parse_entry
{
	const wchar_t *name;
	long character;
	text_parse_proc proc;
};

/* an emoticon and its glyph */
struct s_emoticon
{
	const wchar_t *text;
	long character;
};

static inline s_game_variant *get_game_variant()
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_data_4db0();

	if (!variant)
	{
		variant = &g_54e4a0;
	}
	return variant;
}

static inline void parse_copy(word *buffer, const wchar_t *string)
{
	name_buffer_set((s_name_buffer *)buffer, string);
}

/* ---- the procedures ---- */

/* the characters the font can't show become a box */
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
	if (g_54e7c0 == NONE || g_54e7c4 == NONE)
	{
		goto done;
	}
	{
		s_entry_b *level = level_find_campaign_definition(g_54e7c4);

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
	parse_copy((word *)g_55c2e4, name);
done:
	parse_copy(buffer, g_55c2e4);
}

// @retail 0x22d456
void __stdcall parse_gametype(long string_handle, word *buffer)
{
	s_ui_globals_definition *globals = ui_definition_get();

	if (globals)
	{
		s_game_variant *variant = (s_game_variant *)network_session_interface_get_data_4db0();
		long tag_index = *(long *)((byte *)globals + 0x14c);
		if (!variant)
			variant = &g_54e4a0;
		long name_id;

		switch (variant->field_xcb8724)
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
		localized_text_copy(tag_index, name_id, (word *)&g_55c4e4[k_parse_buffer_length]);
	}
done:
	parse_copy(buffer, g_55c6e4);
}
// @retail 0x22d503
void __stdcall parse_variant(long string_handle, word *buffer)
{
	parse_copy((word *)g_55c4e4, get_game_variant()->name);
	parse_copy(buffer, g_55c4e4);
}

// @retail 0x22d52e
void __stdcall parse_hopper_name(long string_handle, word *buffer)
{
	word name[0x10];
	long hopper = network_session_interface_get_value_49c8();

	if (hopper != NONE)
	{
		g_55c2e0 = hopper;
	}
	if (game_variant_get_name(g_55c2e0, name))
	{
		parse_copy(buffer, name);
	}
}

// @retail 0x22d566
void __stdcall parse_hopper_description(long string_handle, word *buffer)
{
	word description[0x80];
	long hopper = network_session_interface_get_value_49c8();

	if (hopper != NONE)
	{
		g_55c2e0 = hopper;
	}
	if (game_variant_get_description(g_55c2e0, description))
	{
		parse_copy(buffer, description);
	}
}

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

/* the vehicle set and the build number show nothing */
// @retail 0x22d82c
void __stdcall parse_nothing(long string_handle, word *buffer)
{
}

// @retail 0x22d67c
void __stdcall parse_weapon_set(long string_handle, word *buffer)
{
	ui_definition_get_string(0x60000b8, buffer);
}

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
		parse_copy(buffer, (wchar_t *)g_54e5d0.settings.name);
		return;
	}
	player_slot_get_profile(player, &profile, &string_handle);
	parse_copy(buffer, (wchar_t *)&profile.data[2]);
}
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

// @retail 0x22d7a1
void __stdcall parse_new_content(long string_handle, word *buffer)
{
	if (g_51055d)
	{
		unicode_string_format(buffer, (const word *)L"%c", 0xe007);
	}
	else
	{
		buffer[0] = 0;
	}
}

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

// @retail 0x22d82f
void __stdcall parse_leader(long string_handle, word *buffer)
{
	long player_index = session_party_get_leader();

	if (player_index != NONE)
	{
		byte *player = session_party_get_player_properties(player_index);

		if (player)
		{
			parse_copy((word *)g_55c8e4, (wchar_t *)player);
		}
	}
	parse_copy(buffer, g_55c8e4);
}

/* the quality of service values */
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
	g_55cae8 = name_id;
unchanged:
	ui_definition_get_string(g_55cae8, buffer);
}
// @retail 0x22d99e
void __stdcall parse_live_ui_driver_gamertag(long string_handle, word *buffer)
{
#if GAME_BUILD
	/* the name in the player record the window manager keeps at its +0xe94 (0x54e42c); only in retail's image is that
	   0x54e438, which in another program is some other memory */
	ascii_string_to_unicode((const char *)&g_54d598.me94.data[3], buffer, k_parse_buffer_length);
#else
	ascii_string_to_unicode((const char *)0x54e438, buffer, k_parse_buffer_length);
#endif
}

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
		quantity = ((s_game_engine_globals_view *)g_510c4c)->hud_quantity;
	}
	unicode_string_format(buffer, (const word *)L"%d", quantity);
}

// @retail 0x22da0d
void __stdcall parse_hud_betraying_player(long string_handle, word *buffer)
{
	long player_index = NONE;

	if (string_handle == 0xe458)
	{
		player_index = ((s_game_engine_globals_view *)g_510c4c)->betraying_player;
	}
	unicode_string_format(buffer, (const word *)L"??");
	if (player_index != NONE)
	{
		byte *player = record_pool_lookup(g_4e8c24, player_index);

		if (player)
		{
			unicode_string_format(buffer, (const word *)L"%s", player + 0x44);
		}
	}
}

// @retail 0x22da65
void __stdcall parse_hud_scoreboard(long string_handle, word *buffer)
{
	new_hud_get_score_text(string_handle, (s_name_buffer *)buffer);
}

// @retail 0x22da75
void __stdcall parse_ge_round_time_left(long string_handle, word *buffer)
{
	word time[0x14];

	if (g_4e6948->state == 2)
	{
		game_engine_get_clock_text(string_handle, time, NUMBEROF(time));
		parse_copy(buffer, time);
	}
}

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
			g_55cae4 = count;
		}
	}
	ui_definition_get_string(names[g_55cae4], buffer);
}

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

/* sizes in blocks */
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

// @retail 0x22e1ed
void __stdcall parse_animating_thumbstick(long string_handle, word *buffer)
{
	word character[2];
	dword phase = g_54d5b8 % 500;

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

PRIVATE __forceinline long selected_button_22dcbc(s_button_layout const *layout, char index)
{
	if (index != NONE)
		return layout->buttons[index];
	else if (layout->buttons[7] == 7)
		return 6;
	return 7;
}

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
		s_player_view *player = &((s_player_view *)g_4e8c24->data)[player_index & 0xffff];
		s_player_view *const *player_reference = &player;
		long input_user = (*player_reference)->input_user;

		if (input_user != NONE)
		{
			s_button_layout layout;
			long button = 7;
			word thumbstick[k_parse_buffer_length];

			thumbstick[0] = 0;
			character[1] = 0;
			layout = ((s_button_layout *)g_51ea18)[input_user];
			character[0] = '?';
			button = selected_button_22dcbc(&layout, index);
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

// @retail 0x22df04
void __stdcall parse_stick(long string_handle, word *buffer)
{
	long player_index = player_get_index(g_render_view_storage.view_context.local_user);
	word character[4];

	memset(character, 0, sizeof(character));

	if (player_index != NONE)
	{
		s_player_view *player = &((s_player_view *)g_4e8c24->data)[player_index & 0xffff];
		s_player_view *const *player_reference = &player;
		long input_user = (*player_reference)->input_user;

		if (input_user != NONE)
		{
			s_button_layout layout = ((s_button_layout *)g_51ea18)[input_user];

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
/* the player a screen targets, as the window manager keeps it (0x78
   bytes) */
struct s_target_player
{
	long type;
	unsigned __int64 xuid;
	byte unknown0c[0x78 - 0xc];
};

/* a player's identity (0x6a2 bytes) and clan (0x92 bytes) */
#pragma pack(push, 2)
struct s_player_identity_view
{
	unsigned __int64 xuid;
	long unknown08;
	wchar_t field_c_3[0x34b];
};
#pragma pack(pop)

struct s_clan_view
{
	unsigned __int64 clan_id;
	byte unknown08[0x1c - 0x08];
	long level;
	byte unknown20[0x92 - 0x20];
};
#pragma pack(pop)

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
			parse_copy(buffer, identity.field_c_3);
		}
	}
}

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

// @retail 0x22e0df
void __stdcall parse_live_ui_driver_clan_level(long string_handle, word *buffer)
{
	s_clan_view clan;
	long name_id = 0;

	if (player_slot_get_online_status(g_global_4acf62.controller_index, (s_player_slot_blockb82 *)&clan) && clan.clan_id)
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

// @retail 0x22e148
void __stdcall parse_hour(long string_handle, word *buffer)
{
	short hour = (*(SYSTEMTIME *)g_54d598.m1236).wHour;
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
	unicode_string_format(buffer, (const word *)L"%02d", (*(SYSTEMTIME *)g_54d598.m1236).wMinute);
}

// @retail 0x22e196
void __stdcall parse_day(long string_handle, word *buffer)
{
	unicode_string_format(buffer, (const word *)L"%d", (*(SYSTEMTIME *)g_54d598.m1236).wDay);
}

// @retail 0x22e1b3
void __stdcall parse_month(long string_handle, word *buffer)
{
	unicode_string_format(buffer, (const word *)L"%d", (*(SYSTEMTIME *)g_54d598.m1236).wMonth);
}

// @retail 0x22e1d0
void __stdcall parse_year(long string_handle, word *buffer)
{
	unicode_string_format(buffer, (const word *)L"%d", (*(SYSTEMTIME *)g_54d598.m1236).wYear);
}

/* ---- the tables ---- */

const s_emoticon g_44a3f0[] =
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

extern wchar_t const g_458784[] = L"&";
extern wchar_t const g_458770[] = L"a-button";
extern wchar_t const g_45875c[] = L"b-button";
extern wchar_t const g_458748[] = L"x-button";
extern wchar_t const g_458734[] = L"y-button";
extern wchar_t const g_458718[] = L"black-button";
extern wchar_t const g_4586fc[] = L"white-button";
extern wchar_t const g_4586e0[] = L"left-trigger";
extern wchar_t const g_4586c4[] = L"right-trigger";
extern wchar_t const g_4586b4[] = L"dpad-up";
extern wchar_t const g_4586a0[] = L"dpad-down";
extern wchar_t const g_45868c[] = L"dpad-left";
extern wchar_t const g_458674[] = L"dpad-right";
extern wchar_t const g_458658[] = L"start-button";
extern wchar_t const g_458640[] = L"back-button";
extern wchar_t const g_458628[] = L"left-thumb";
extern wchar_t const g_458610[] = L"right-thumb";
extern wchar_t const g_4585f8[] = L"left-stick";
extern wchar_t const g_4585e0[] = L"right-stick";
extern wchar_t const g_4585d0[] = L"mapname";
extern wchar_t const g_4585bc[] = L"gametype";
extern wchar_t const g_4585ac[] = L"variant";
extern wchar_t const g_458594[] = L"hopper_name";
extern wchar_t const g_45856c[] = L"hopper_description";
extern wchar_t const g_458540[] = L"motion_sensor_enabled";
extern wchar_t const g_458524[] = L"teams_enabled";
extern wchar_t const g_45850c[] = L"vehicle_set";
extern wchar_t const g_4584f4[] = L"weapon_set";
extern wchar_t const g_4584c8[] = L"player0_profile_name";
extern wchar_t const g_45849c[] = L"player1_profile_name";
extern wchar_t const g_458470[] = L"player2_profile_name";
extern wchar_t const g_458444[] = L"player3_profile_name";
extern wchar_t const g_458420[] = L"player0_gamertag";
extern wchar_t const g_4583fc[] = L"player1_gamertag";
extern wchar_t const g_4583d8[] = L"player2_gamertag";
extern wchar_t const g_4583b4[] = L"player3_gamertag";
extern wchar_t const g_4583a0[] = L"countdown";
extern wchar_t const g_458350[] = L"name_of_last_person_to_delay_countdown";
extern wchar_t const g_458334[] = L"build_number";
extern wchar_t const g_458324[] = L"leader";
extern wchar_t const g_458318[] = L"qprs";
extern wchar_t const g_45830c[] = L"qprr";
extern wchar_t const g_458300[] = L"qpimi";
extern wchar_t const g_4582f4[] = L"qpime";
extern wchar_t const g_4582e8[] = L"qbwd";
extern wchar_t const g_4582dc[] = L"qbwu";
extern wchar_t const g_4582d0[] = L"qmaxm";
extern wchar_t const g_4582c4[] = L"qebw";
extern wchar_t const g_4582b8[] = L"qnat";
extern wchar_t const g_458280[] = L"active_multiplayer_protocol";
extern wchar_t const g_458250[] = L"live_ui_driver_gamertag";
extern wchar_t const g_45821c[] = L"live_ui_driver_clan_name";
extern wchar_t const g_458200[] = L"battle_rifle";
extern wchar_t const g_4581f4[] = L"bomb";
extern wchar_t const g_4581dc[] = L"brute_shot";
extern wchar_t const g_4581cc[] = L"carbine";
extern wchar_t const g_4581c0[] = L"flag";
extern wchar_t const g_4581a8[] = L"flak_cannon";
extern wchar_t const g_45818c[] = L"flamethrower";
extern wchar_t const g_458178[] = L"fuel_rod";
extern wchar_t const g_458168[] = L"magnum";
extern wchar_t const g_458158[] = L"needler";
extern wchar_t const g_458148[] = L"oddball";
extern wchar_t const g_45812c[] = L"plasma_pistol";
extern wchar_t const g_458110[] = L"plasma_rifle";
extern wchar_t const g_4580f4[] = L"plasma_sword";
extern wchar_t const g_4580d4[] = L"rocket_launcher";
extern wchar_t const g_4580c4[] = L"shotgun";
extern wchar_t const g_4580bc[] = L"smg";
extern wchar_t const g_4580a0[] = L"silenced_smg";
extern wchar_t const g_458090[] = L"sniper";
extern wchar_t const g_458078[] = L"beam_rifle";
extern wchar_t const g_45805c[] = L"disintegrator";
extern wchar_t const g_458030[] = L"sentinel_beam_weapon";
extern wchar_t const g_458000[] = L"sentinel_needle_weapon";
extern wchar_t const g_457fd0[] = L"sentinel_grenade_weapon";
extern wchar_t const g_457fa0[] = L"sentinel_charge_weapon";
extern wchar_t const g_457f78[] = L"brute_plasma_rifle";
extern wchar_t const g_457f5c[] = L"hud_quantity";
extern wchar_t const g_457f30[] = L"hud_betraying_player";
extern wchar_t const g_457f08[] = L"ge_round_time_left";
extern wchar_t const g_457ed8[] = L"target_player_gamertag";
extern wchar_t const g_457eb4[] = L"game_player_count";
extern wchar_t const g_457e94[] = L"coop_level_name";
extern wchar_t const g_457e64[] = L"coop_level_description";
extern wchar_t const g_457e44[] = L"coop_difficulty";
extern wchar_t const g_457e0c[] = L"hud_scoreboard_player_score";
extern wchar_t const g_457dc8[] = L"hud_scoreboard_other_player_score";
extern wchar_t const g_457d8c[] = L"hud_scoreboard_variant_name";
extern wchar_t const g_457d58[] = L"hud_scoreboard_time_left";
extern wchar_t const g_457d24[] = L"edit_player_profile_name";
extern wchar_t const g_457cf8[] = L"player_profile_blocks";
extern wchar_t const g_457cd0[] = L"game_variant_blocks";
extern wchar_t const g_457cb0[] = L"playlist_blocks";
extern wchar_t const g_457c8c[] = L"saved_film_blocks";
extern wchar_t const g_457c5c[] = L"target_player_clan_name";
extern wchar_t const g_457c20[] = L"target_player_game_title_name";
extern wchar_t const g_457bec[] = L"target_player_clan_level";
extern wchar_t const g_457bb8[] = L"live_ui_driver_clan_level";
extern wchar_t const g_457ba8[] = L"hour_12";
extern wchar_t const g_457b98[] = L"hour_24";
extern wchar_t const g_457b88[] = L"minute";
extern wchar_t const g_457b80[] = L"day";
extern wchar_t const g_457b74[] = L"month";
extern wchar_t const g_457b68[] = L"year";
extern wchar_t const g_457b48[] = L"saved_game_size";
extern wchar_t const g_457b0c[] = L"total_minimal_storage_blocks";
extern wchar_t const g_457af4[] = L"button_jump";
extern wchar_t const g_457ac8[] = L"button_switch_grenade";
extern wchar_t const g_457a9c[] = L"button_action_reload";
extern wchar_t const g_457a70[] = L"button_switch_weapon";
extern wchar_t const g_457a48[] = L"button_melee_attack";
extern wchar_t const g_457a24[] = L"button_flashlight";
extern wchar_t const g_4579f8[] = L"button_throw_grenade";
extern wchar_t const g_4579e0[] = L"button_fire";
extern wchar_t const g_4579c4[] = L"button_start";
extern wchar_t const g_4579ac[] = L"button_back";
extern wchar_t const g_457990[] = L"button_crouch";
extern wchar_t const g_45796c[] = L"button_scope_zoom";
extern wchar_t const g_457948[] = L"button_lean_left";
extern wchar_t const g_457924[] = L"button_lean_right";
extern wchar_t const g_457908[] = L"button_accept";
extern wchar_t const g_4578ec[] = L"button_cancel";
extern wchar_t const g_4578d4[] = L"stick_move";
extern wchar_t const g_4578bc[] = L"stick_look";
extern wchar_t const g_457888[] = L"animating_left_thumbstick";
extern wchar_t const g_457850[] = L"animating_right_thumbstick";
extern wchar_t const g_457824[] = L"matchmaking_countdown";
extern wchar_t const g_45780c[] = L"new-content";
extern wchar_t const g_4577e8[] = L"map_load_percent";
extern wchar_t const g_4577c4[] = L"button_dual_fire";

s_text_parse_entry g_470200[] =
{
	{ g_458784, 0x26, 0 },
	{ g_458770, 0xe100, 0 },
	{ g_45875c, 0xe101, 0 },
	{ g_458748, 0xe102, 0 },
	{ g_458734, 0xe103, 0 },
	{ g_458718, 0xe104, 0 },
	{ g_4586fc, 0xe105, 0 },
	{ g_4586e0, 0xe106, 0 },
	{ g_4586c4, 0xe107, 0 },
	{ g_4586b4, 0xe108, 0 },
	{ g_4586a0, 0xe109, 0 },
	{ g_45868c, 0xe10a, 0 },
	{ g_458674, 0xe10b, 0 },
	{ g_458658, 0xe10c, 0 },
	{ g_458640, 0xe10d, 0 },
	{ g_458628, 0xe10e, 0 },
	{ g_458610, 0xe10f, 0 },
	{ g_4585f8, 0xe110, 0 },
	{ g_4585e0, 0xe111, 0 },
	{ g_4585d0, 0xe408, parse_mapname },
	{ g_4585bc, 0xe409, parse_gametype },
	{ g_4585ac, 0xe40a, parse_variant },
	{ g_458594, 0xe43a, parse_hopper_name },
	{ g_45856c, 0xe43b, parse_hopper_description },
	{ g_458540, 0xe40b, parse_motion_sensor_enabled },
	{ g_458524, 0xe40c, parse_teams_enabled },
	{ g_45850c, 0xe40d, parse_nothing },
	{ g_4584f4, 0xe40e, parse_weapon_set },
	{ g_4584c8, 0xe40f, parse_player_profile_name },
	{ g_45849c, 0xe410, parse_player_profile_name },
	{ g_458470, 0xe411, parse_player_profile_name },
	{ g_458444, 0xe412, parse_player_profile_name },
	{ g_458420, 0xe429, parse_player_gamertag },
	{ g_4583fc, 0xe42a, parse_player_gamertag },
	{ g_4583d8, 0xe42b, parse_player_gamertag },
	{ g_4583b4, 0xe42c, parse_player_gamertag },
	{ g_4583a0, 0xe413, parse_countdown },
	{ g_458350, 0xe414, parse_name_of_last_person_to_delay_countdown },
	{ g_458334, 0xe415, parse_nothing },
	{ g_458324, 0xe416, parse_leader },
	{ g_458318, 0xe417, parse_qos },
	{ g_45830c, 0xe418, parse_qos },
	{ g_458300, 0xe419, parse_qos },
	{ g_4582f4, 0xe41a, parse_qos },
	{ g_4582e8, 0xe41b, parse_qos },
	{ g_4582dc, 0xe41c, parse_qos },
	{ g_4582d0, 0xe41d, parse_qos },
	{ g_4582c4, 0xe432, parse_qos },
	{ g_4582b8, 0xe41e, parse_qos },
	{ g_458280, 0xe41f, parse_active_multiplayer_protocol },
	{ g_458250, 0xe420, parse_live_ui_driver_gamertag },
	{ g_45821c, 0xe421, parse_live_ui_driver_clan_name },
	{ g_458200, 0xe112, 0 },
	{ g_4581f4, 0xe113, 0 },
	{ g_4581dc, 0xe114, 0 },
	{ g_4581cc, 0xe115, 0 },
	{ g_4581c0, 0xe116, 0 },
	{ g_4581a8, 0xe117, 0 },
	{ g_45818c, 0xe118, 0 },
	{ g_458178, 0xe119, 0 },
	{ g_458168, 0xe11a, 0 },
	{ g_458158, 0xe11b, 0 },
	{ g_458148, 0xe11c, 0 },
	{ g_45812c, 0xe11d, 0 },
	{ g_458110, 0xe11e, 0 },
	{ g_4580f4, 0xe11f, 0 },
	{ g_4580d4, 0xe120, 0 },
	{ g_4580c4, 0xe121, 0 },
	{ g_4580bc, 0xe122, 0 },
	{ g_4580a0, 0xe12b, 0 },
	{ g_458090, 0xe123, 0 },
	{ g_458078, 0xe124, 0 },
	{ g_45805c, 0xe125, 0 },
	{ g_458030, 0xe126, 0 },
	{ g_458000, 0xe127, 0 },
	{ g_457fd0, 0xe128, 0 },
	{ g_457fa0, 0xe129, 0 },
	{ g_457f78, 0xe12a, 0 },
	{ g_457f5c, 0xe422, parse_hud_quantity },
	{ g_457f30, 0xe458, parse_hud_betraying_player },
	{ g_457f08, 0xe423, parse_ge_round_time_left },
	{ g_457ed8, 0xe424, parse_target_player_gamertag },
	{ g_457eb4, 0xe425, parse_game_player_count },
	{ g_457e94, 0xe426, parse_coop_level_name },
	{ g_457e64, 0xe427, parse_coop_level_description },
	{ g_457e44, 0xe428, parse_coop_difficulty },
	{ g_457e0c, 0xe42d, parse_hud_scoreboard },
	{ g_457dc8, 0xe42e, parse_hud_scoreboard },
	{ g_457d8c, 0xe42f, parse_hud_scoreboard },
	{ g_457d58, 0xe430, parse_hud_scoreboard },
	{ g_457d24, 0xe431, parse_player_profile_name },
	{ g_457cf8, 0xe433, parse_blocks },
	{ g_457cd0, 0xe434, parse_blocks },
	{ g_457cb0, 0xe435, parse_blocks },
	{ g_457c8c, 0xe436, parse_blocks },
	{ g_457c5c, 0xe437, parse_target_player_clan_name },
	{ g_457c20, 0xe438, parse_target_player_game_title_name },
	{ g_457bec, 0xe43c, parse_target_player_clan_level },
	{ g_457bb8, 0xe43d, parse_live_ui_driver_clan_level },
	{ g_457ba8, 0xe43e, parse_hour },
	{ g_457b98, 0xe43f, parse_hour },
	{ g_457b88, 0xe440, parse_minute },
	{ g_457b80, 0xe441, parse_day },
	{ g_457b74, 0xe442, parse_month },
	{ g_457b68, 0xe443, parse_year },
	{ g_457b48, 0xe444, parse_blocks },
	{ g_457b0c, 0xe445, parse_blocks },
	{ g_457af4, 0xe446, parse_button },
	{ g_457ac8, 0xe447, parse_button },
	{ g_457a9c, 0xe448, parse_button },
	{ g_457a70, 0xe449, parse_button },
	{ g_457a48, 0xe44a, parse_button },
	{ g_457a24, 0xe44b, parse_button },
	{ g_4579f8, 0xe44c, parse_button },
	{ g_4579e0, 0xe44d, parse_button },
	{ g_4579c4, 0xe44e, parse_button },
	{ g_4579ac, 0xe44f, parse_button },
	{ g_457990, 0xe450, parse_button },
	{ g_45796c, 0xe451, parse_button },
	{ g_457948, 0xe452, parse_button },
	{ g_457924, 0xe453, parse_button },
	{ g_457908, 0xe454, parse_button },
	{ g_4578ec, 0xe455, parse_button },
	{ g_4578d4, 0xe456, parse_stick },
	{ g_4578bc, 0xe457, parse_stick },
	{ g_457888, 0xe459, parse_animating_thumbstick },
	{ g_457850, 0xe45a, parse_animating_thumbstick },
	{ g_457824, 0xe45b, parse_matchmaking_countdown },
	{ g_45780c, 0xe45c, parse_new_content },
	{ g_4577e8, 0xe45d, parse_map_load_percent },
	{ g_4577c4, 0xe45e, parse_button }
};

/* fills in the string's special characters and emoticons, as long as the
   string stays shorter than the maximum length */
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
			for (i = 0; i < NUMBEROF(g_470200); i++)
			{
				if (c == g_470200[i].character)
				{
					if (g_470200[i].proc)
					{
						replacement[0] = 0;
						g_470200[i].proc(c, replacement);
						replaced_length = 1;
						goto replace;
					}
					break;
				}
			}
		}
		for (i = 0; i < NUMBEROF(g_44a3f0); i++)
		{
			long text_length = wcslen(g_44a3f0[i].text);
			wchar_t const *text = g_44a3f0[i].text;

			if (!wcsncmp(text, character, text_length))
			{
				word glyph[2];

				glyph[0] = (word)g_44a3f0[i].character;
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

/* parses a string in place */
// @retail 0x22d2b7
void parse_text(word *string)
{
	word buffer[k_parse_buffer_length];

	unicode_string_copy(buffer, string, k_parse_buffer_length);
	parse_text_substitutions(buffer, k_parse_buffer_length);
	parse_copy(string, buffer);
}
