// @flags /O2 /arch:SSE /Gr
/* What the machines of a session tell each other about players, rules and matches, packed as a stream of bits.
   Each kind has an encoder and a decoder that go through the fields in the same order:
   game_variant_encode and game_variant_decode for the rules of a game,
   player_properties_encode and player_properties_decode for one player's name, appearance, clan, team and
   matchmaking levels, and matchmaking_session_encode and matchmaking_session_decode for a match that takes players.
   The appearance has a pair of its own, player_appearance_encode and player_appearance_decode, which other messages use
   as well. The description of a match travels with the reply to a probe: a party that searches for a match probes the
   host, which means that it measures the connection to it.

   For matchmaking, start at matchmaking_session_rate_players, the long function at the end. It checks the players of a
   match against its playlist and works out which party sizes may still join. If that succeeds, the host adds the
   bandwidth that network_session_estimate_hosting_capacity gives for the member best placed to host.
   session_players_share_clan tells whether a whole party belongs to one clan.

   The functions at the top, and transport_get_title_address further down, belong to the transport, the layer that sends
   the packets. They find this console's own address, convert addresses, open secure connections, draw random
   identifiers and manage the pool of quality of service lookups. One lookup probes other consoles or the online service.

   A member is one machine in a session. A hopper is a matchmaking playlist. */

#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include "data_array.h"
#include "data_iterator.h"
#include "globals.h"
#include "bitstream.h"
#include "network_address_checks.h"
#include "bitstream_vectors.h"
#include "player_team_colors.h"
#include <xtl.h>
#include <string.h>
#include "network_qos.h"
#include "transport_random.h"
#include "bitstream_reading_and_writing.h"
#include "player_configuration_checks.h"
#include "matchmaking_hopper_list.h"
#include "network_session_host_and_peers.h"
#include "team_balancing.h"
#include "network_session_membership.h"
#include "xnet_key_registry.h"
#include "network_session_records.h"
#include "network_session_codecs.h"
#include "network_session_messages.h"
#include "network_session_description.h"
#include "network_configuration_records.h"
#include "game_variant_validation.h"
#include "saved_game_variant_types.h"
#include "session_states.h"
#include "network_session_summary.h"
#include "online_clan_name_cache.h"
#include "layout_checks.h"
#include "matchmaking_hopper.h"
#include "online_tasks.h"

enum
{
	k_maximum_qos_lookups = 32,
	k_qos_alignment_bits = 0,       /* the pool's records can start at any byte */
	k_qos_reply_byte_alignment = 1,
	k_solo_party_mask = 1           /* bit zero of a mask of party sizes, a party of one */
};

/* Eight zero bytes, which transport_get_random_identifier never gives. They are the first of the twelve in
   g_network_empty_identifier. */
const byte *g_transport_zero_identifier = g_network_empty_identifier;

/* The allocator that takes its memory from the system page by page. The pool of lookups here, the online tasks and
   many caches use it. virtual_memory.cpp defines the object as the address of its table of functions, hence the cast. */
extern const void *g_virtual_memory_allocator;
c_data_allocator *g_memory_virtual_allocator = (c_data_allocator *)&g_virtual_memory_allocator;

#define k_ipv4_upper_middle_byte_mask 0xff0000
#define k_ipv4_lower_middle_byte_mask 0xff00

// Converts an IPv4 address between host and network byte order. The masks pick out the two middle
// bytes, which trade places with one-byte shifts. The outer bytes move three places each.
static __inline dword byte_swap_long(dword address)
{
	return (((address & k_ipv4_upper_middle_byte_mask) | (address >> 16)) >> 8) |
		(((address << 16) | (address & k_ipv4_lower_middle_byte_mask)) << 8);
}

// Looks up this console's own network address and returns true once it has one. XNet, the console's network library,
// calls it the title address, after its word for the running game.
// Each call retries a pending or unsuccessful lookup. After a success is_title_address_resolved
// keeps later calls from repeating it.
// @retail 0x7a9b0
bool transport_title_address_update(void)
{
	if (!g_transport_and_bandwidth_globals.is_title_address_resolved)
	{
		XNADDR xna;
		dword flags;

		memset(g_transport_and_bandwidth_globals.title_xnet_address, 0, sizeof(XNADDR));
		memset(&g_transport_and_bandwidth_globals.title_ip_address, 0, sizeof(s_network_address_and_port));

		flags = XNetGetTitleXnAddr(&xna);
		if (flags != XNET_GET_XNADDR_PENDING)
		{
			if (flags != XNET_GET_XNADDR_NONE)
			{
				g_transport_and_bandwidth_globals.has_own_address = true;
				// The transport keeps the console address as a block of bytes the size of an XNADDR.
				*(XNADDR *)g_transport_and_bandwidth_globals.title_xnet_address = xna;
				// The IPv4 address counts only if it was set by hand (static), by a router (DHCP) or by the internet
				// provider (PPPoE). Otherwise it stays zero.
				if (flags & (XNET_GET_XNADDR_STATIC | XNET_GET_XNADDR_DHCP | XNET_GET_XNADDR_PPPOE))
				{
					g_transport_and_bandwidth_globals.title_ip_address.address_length = k_ipv4_address_length;
					// The original has the byte swap written out here, not the helper above.
					g_transport_and_bandwidth_globals.title_ip_address.ipv4_address =
						(((xna.ina.s_addr & k_ipv4_upper_middle_byte_mask) | (xna.ina.s_addr >> 16)) >> 8) |
						(((xna.ina.s_addr << 16) | (xna.ina.s_addr & k_ipv4_lower_middle_byte_mask)) << 8);
					g_transport_and_bandwidth_globals.title_ip_address.port = 0;
				}
				g_transport_and_bandwidth_globals.is_title_address_resolved = true;
			}
			else
				g_transport_and_bandwidth_globals.has_own_address = false;
		}
	}
	return g_transport_and_bandwidth_globals.is_title_address_resolved;
}

// Converts another console's IPv4 address to an XNADDR, the full network address by which a session knows a machine,
// and returns true on success. A zero address fails.
// The session decides how. With uses_local_addresses set, the address is enough by itself: it becomes the IPv4 field of
// the XNADDR, in network byte order, and the rest stays zero. Otherwise it must stand for a secure connection: its first
// octet is zero, and XNet knows the XNADDR and the session ID behind it.
// The transport's registry of session keys then gives the key for that ID and the index of its entry.
// Without an entry, with local addresses and on failure, the key is zero and the index NONE.
// index_out, kid_out (the session ID) and key_out may be NULL.
// @retail 0x7ab60
bool transport_security_resolve_address(const s_network_address_and_port *address, long uses_local_addresses,
	long *index_out, XNKID *kid_out, XNKEY *key_out, XNADDR *xnaddr_out)
{
	bool result = false;
	long index = NONE;
	dword ina;
	XNKID kid;
	XNKEY key;

	memset(&kid, 0, sizeof(kid));
	memset(&key, 0, sizeof(key));

	if (address->address_length == k_ipv4_address_length && address->ipv4_address)
	{
		// Local sessions need only the address in network byte order.
		if (uses_local_addresses)
		{
			ina = byte_swap_long(address->ipv4_address);
			memset(xnaddr_out, 0, sizeof(*xnaddr_out));
			xnaddr_out->ina.s_addr = ina;
			result = true;
		}
		else if (transport_address_to_secure_xnet_ip(address, &ina))
		{
			IN_ADDR in_addr;

			// XNet supplies the session ID for the key lookup.
			in_addr.s_addr = ina;
			if (XNetInAddrToXnAddr(in_addr, xnaddr_out, &kid) == 0)
			{
				long i;
				s_xnet_registry_entry *entry;

				result = true;
				for (i = 0; i < k_session_key_count; i++)
				{
					entry = SESSION_KEY_ENTRY(i);
					if (entry->valid && memcmp(&entry->kid, &kid, sizeof(kid)) == 0)
					{
						index = i;
						key = entry->key;
						break;
					}
				}
			}
		}
	}
	// Without a matching entry the key stays all zeros.
	if (index_out)
	{
		*index_out = index;
	}
	if (kid_out)
	{
		*kid_out = kid;
	}
	if (key_out)
	{
		*key_out = key;
	}

	return result;
}

// This separate declaration keeps the original compiler from inlining the function below.
__declspec(noinline) bool transport_security_connect(const s_network_address_and_port *address);

// Requests a secure connection to the address and returns true if the network library starts the attempt.
// The observer checks its status separately.
// @retail 0x7acc0
bool transport_security_connect(const s_network_address_and_port *address)
{
	bool result = false;
	dword ina;

	if (transport_address_to_secure_xnet_ip(address, &ina))
	{
		IN_ADDR in_addr;

		in_addr.s_addr = ina;
		if (XNetConnect(in_addr) == 0)
			result = true;
	}

	return result;
}

// Gives the state of the secure connection to an address as an e_transport_connect_status. An address that cannot be
// converted and an unknown state give _transport_connect_status_invalid.
// The cases are the network library's own numbers, which the enumeration repeats.
// @retail 0x7acf0
long transport_security_get_connect_status(const s_network_address_and_port *address)
{
	dword ina;

	if (transport_address_to_secure_xnet_ip(address, &ina))
	{
		IN_ADDR in_addr;

		in_addr.s_addr = ina;
		switch (XNetGetConnectStatus(in_addr))
		{
		case _transport_connect_status_idle:
			return _transport_connect_status_idle;
		case _transport_connect_status_pending:
			return _transport_connect_status_pending;
		case _transport_connect_status_connected:
			return _transport_connect_status_connected;
		case _transport_connect_status_lost:
			return _transport_connect_status_lost;
		}
	}

	return _transport_connect_status_invalid;
}

// Fills the buffer with a random identifier of eight bytes that are not all zero. A System Link search uses one
// to recognize its replies. Each join attempt gets one too. A cancellation repeats it.
// It has the size of a session ID (XNKID).
// @retail 0x7ad50
void transport_get_random_identifier(byte *buffer)
{
	do
	{
		transport_get_random_bytes(sizeof(XNKID), buffer);
	}
	while (memcmp(g_transport_zero_identifier, buffer, sizeof(XNKID)) == 0);
}

// Saves this console's six-byte Ethernet address, by which game results tell the machines apart. If the lookup gives
// no address, six zeros are saved.
// @retail 0x7ae70
void transport_store_hardware_address(void)
{
	XNADDR xna;

	memset(&xna, 0, sizeof(xna));
	XNetGetTitleXnAddr(&xna);
	memcpy(g_transport_and_bandwidth_globals.hardware_address, xna.abEnet, sizeof(xna.abEnet));
}

// Allocates the pool of quality of service lookups. transport_start_network_libraries makes it available later.
// @retail 0x7b3e0
void qos_attempts_initialize(void)
{
	// Clears the fields from are_qos_attempts_available through qos_attempts.
	memset(&g_transport_and_bandwidth_globals.are_qos_attempts_available, 0,
		offsetof(s_transport_and_bandwidth_globals, qos_attempts) + sizeof(g_transport_and_bandwidth_globals.qos_attempts) -
		offsetof(s_transport_and_bandwidth_globals, are_qos_attempts_available));
	g_transport_and_bandwidth_globals.qos_attempts = data_new_inlined("transport qos attempts", k_maximum_qos_lookups,
		sizeof(s_qos_lookup), k_qos_alignment_bits, g_memory_virtual_allocator);
}

// Frees every lookup slot at shutdown, even if the transport fails to release a probe,
// and marks the pool unavailable.
// @retail 0x7b430
void qos_attempts_release_all(void)
{
	if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
	{
		s_data_datum_iterator iterator;
		iterator.data = g_transport_and_bandwidth_globals.qos_attempts;
		iterator.index = NONE;
		s_record_pool *pool = g_transport_and_bandwidth_globals.qos_attempts;
		long index;

		while ((index = data_find_index(iterator.data, iterator.index + 1)) != NONE)
		{
			data_datum_iterator_set_current(&iterator, pool, index);
			qos_release(iterator.datum_index);
		}
		g_transport_and_bandwidth_globals.qos_attempts->valid = 0;
		g_transport_and_bandwidth_globals.are_qos_attempts_available = false;
	}
}

// How many bits the rules of a game take. A setting without a constant here takes as many as its highest valid value
// needs (STREAM_WRITE_RANGE). Most maxima come from game_variant_validation.h. The player and team limits
// come from globals.h.
enum
{
	k_variant_header_flag_bits = 1,                /* s_game_variant::flags */
	k_variant_text_index_bits = 7,                 /* an index plus one */
	k_variant_rule_flag_bits = 15,
	k_variant_number_bits = 16,                    /* scores, lives and seconds */
	k_variant_flag_mode_bits = 8,                  /* Capture the Flag and Assault flags */
	k_variant_slayer_flag_bits = 3,
	k_variant_ball_flag_bits = 3,
	k_variant_king_flag_bits = 5,
	k_variant_juggernaut_flag_bits = 7,

	/* The stream has room for 3 in menu setting 0x0e, though game_variant_validate_or_reset accepts only
	   0 through 2. What settings 0x0e and 0x0f do in play is unknown. */
	k_highest_encoded_setting_0e = 3
};

/* Writes a value from 0 through maximum in the fewest bits that can hold maximum. The loop counts those bits. */
#define STREAM_WRITE_RANGE(stream, value, maximum) \
	{ \
		long bits = 0; \
		do \
		{ \
			bits++; \
		} \
		while (((1 << bits) - 1) < (maximum)); \
		bitstream_write_number_checked((stream), (value), bits); \
	}

// Writes the game variant's shared rules followed by the settings for its game type.
// An inactive variant sends only the game type.
// @retail 0x7cc50
void __stdcall game_variant_encode(s_bitstream *stream, void *variant_data)
{
	const s_game_variant *variant = (const s_game_variant *)variant_data;
	long i;

	stream_write_checked(stream, variant->engine_type, k_engine_type_bits);
	if (variant->engine_type != _match_engine_inactive)
	{
		// The name and the index of the preset's description come before the rules. A variant without a preset
		// has the index NONE, sent as zero.
		stream_write_checked(stream, variant->flags, k_variant_header_flag_bits);
		i = 0;
		for (; i < k_variant_name_capacity; i++)
		{
			word character = variant->name[i];
			bitstream_write_number(stream, character, k_stream_word_bits);
			if (character == 0)
				break;
		}
		stream_write_checked(stream, variant->preset_text_index + 1, k_variant_text_index_bits);

		// Round limits, lives and team rules apply across game types.
		stream_write_checked(stream, variant->rule_flags, k_variant_rule_flag_bits);
		STREAM_WRITE_RANGE(stream, variant->round_limit, k_variant_max_round_limit);
		stream_write_checked(stream, variant->score_limit, k_variant_number_bits);
		stream_write_checked(stream, variant->round_time_limit, k_variant_number_bits);
		STREAM_WRITE_RANGE(stream, variant->menu_setting_0e, k_highest_encoded_setting_0e);
		STREAM_WRITE_RANGE(stream, variant->menu_setting_0f, k_variant_setting_0f_limit);
		STREAM_WRITE_RANGE(stream, variant->living_player_limit, k_variant_player_limit);
		stream_write_checked(stream, variant->starting_lives, k_variant_number_bits);
		stream_write_checked(stream, variant->respawn_time, k_variant_number_bits);
		stream_write_checked(stream, variant->suicide_penalty_time, k_variant_number_bits);
		STREAM_WRITE_RANGE(stream, variant->shield_mode, k_variant_max_shield_mode);
		STREAM_WRITE_RANGE(stream, variant->team_scoring, k_variant_max_team_scoring);
		STREAM_WRITE_RANGE(stream, variant->team_respawn_mode, k_variant_max_team_respawn_mode);
		stream_write_checked(stream, variant->betrayal_penalty_time, k_variant_number_bits);
		STREAM_WRITE_RANGE(stream, variant->team_limit, k_variant_team_limit);

		// The map gives each vehicle placement a kind from 1 through 7, which selects one of the seven choices below.
		// A choice of zero keeps the map's own vehicle. The highest choice depends on the kind.
		STREAM_WRITE_RANGE(stream, variant->vehicle_respawn_rate, k_variant_max_respawn_rate);
		STREAM_WRITE_RANGE(stream, variant->first_vehicle_choice, k_variant_max_vehicle_choice_1_2);
		STREAM_WRITE_RANGE(stream, variant->second_vehicle_choice, k_variant_max_vehicle_choice_1_2);
		STREAM_WRITE_RANGE(stream, variant->third_vehicle_choice, k_variant_max_vehicle_choice_3_5);
		STREAM_WRITE_RANGE(stream, variant->fourth_vehicle_choice, k_variant_max_vehicle_choice_3_5);
		STREAM_WRITE_RANGE(stream, variant->fifth_vehicle_choice, k_variant_max_vehicle_choice_3_5);
		STREAM_WRITE_RANGE(stream, variant->sixth_vehicle_choice, k_variant_max_vehicle_choice_6_7);
		STREAM_WRITE_RANGE(stream, variant->seventh_vehicle_choice, k_variant_max_vehicle_choice_6_7);

		STREAM_WRITE_RANGE(stream, variant->map_pickup_palette, k_variant_max_pickup_palette);
		STREAM_WRITE_RANGE(stream, variant->weapon_respawn_rate, k_variant_max_respawn_rate);
		STREAM_WRITE_RANGE(stream, variant->primary_starting_weapon, k_variant_max_starting_weapon);
		STREAM_WRITE_RANGE(stream, variant->secondary_starting_weapon, k_variant_max_starting_weapon);

		// Only the selected game type uses the last fields of the variant.
		switch (variant->engine_type)
		{
		// Assault sends the bomb arming and fuse times in seconds, then goes on into the settings that it shares
		// with Capture the Flag.
		case _match_engine_assault:
			stream_write_checked(stream, variant->flag.bomb_arming_time, k_variant_number_bits);
			stream_write_checked(stream, variant->flag.bomb_fuse_time, k_variant_number_bits);
		case _match_engine_capture_the_flag:
			stream_write_checked(stream, variant->flag.flags, k_variant_flag_mode_bits);
			stream_write_checked(stream, variant->flag.reset_time, k_variant_number_bits);
			STREAM_WRITE_RANGE(stream, variant->flag.carrier_speed, k_variant_max_speed);
			STREAM_WRITE_RANGE(stream, variant->flag.carrier_damage, k_variant_max_carrier_damage);
			STREAM_WRITE_RANGE(stream, variant->flag.marker_mode, k_variant_max_marker_mode);
			STREAM_WRITE_RANGE(stream, variant->flag.objective_mode, k_variant_max_objective_mode);
			return;
		case _match_engine_slayer:
			stream_write_checked(stream, variant->engine_flags, k_variant_slayer_flag_bits);
			break;
		case _match_engine_oddball:
			stream_write_checked(stream, variant->ball.flags, k_variant_ball_flag_bits);
			STREAM_WRITE_RANGE(stream, variant->ball.ball_count, k_variant_max_balls);
			STREAM_WRITE_RANGE(stream, variant->ball.carrier_damage, k_variant_max_carrier_damage);
			STREAM_WRITE_RANGE(stream, variant->ball.carrier_speed, k_variant_max_speed);
			STREAM_WRITE_RANGE(stream, variant->ball.marker_mode, k_variant_max_marker_mode);
			break;
		// King and Juggernaut share a field for the hill move interval or the Juggernaut's speed.
		case _match_engine_king_of_the_hill:
			stream_write_checked(stream, variant->king.flags, k_variant_king_flag_bits);
			stream_write_checked(stream, variant->king.mode_parameter, k_variant_number_bits);
			return;
		case _match_engine_juggernaut:
			stream_write_checked(stream, variant->king.flags, k_variant_juggernaut_flag_bits);
			STREAM_WRITE_RANGE(stream, variant->king.mode_parameter, k_variant_max_speed);
			break;
		case _match_engine_territories:
			STREAM_WRITE_RANGE(stream, variant->territories.territory_count, k_variant_max_territories);
			stream_write_checked(stream, variant->territories.neutralization_time, k_variant_number_bits);
			stream_write_checked(stream, variant->territories.capture_time, k_variant_number_bits);
			break;
		default:
			__assume(0);
		}
	}
}

#undef STREAM_WRITE_RANGE

// The bits that a player's properties and the description of a match take.
enum
{
	k_appearance_color_bits = 5,                   /* a color plus one */
	k_appearance_model_bits = 3,                   /* a model plus one */

	k_player_team_bits = 4,
	k_player_handicap_bits = 2,
	k_player_access_level_bits = 3,
	k_player_access_level_count = 1 << k_player_access_level_bits,

	// The playlist index here has no extra code for NONE.
	k_payload_hopper_index_bits = 4,
	k_payload_group_count_bits = 4
};

// Reads the player's colors, model and emblem and returns true if player_appearance_is_valid accepts them.
// A zero color or model code means NONE. Emblem indices and flags keep their stored values.
// The result says nothing about the stream. The message that contains the appearance checks it for overflow at its end.
// @retail 0x7efa0
bool player_appearance_decode(s_bitstream *stream, s_player_appearance *appearance)
{
	memset(appearance, 0, sizeof(*appearance));
	appearance->colors[0] = (char)(bitstream_read_number(stream, k_appearance_color_bits) - 1);
	appearance->colors[1] = (char)(bitstream_read_number(stream, k_appearance_color_bits) - 1);
	appearance->colors[2] = (char)(bitstream_read_number(stream, k_appearance_color_bits) - 1);
	appearance->colors[3] = (char)(bitstream_read_number(stream, k_appearance_color_bits) - 1);
	appearance->model = (char)(bitstream_read_number(stream, k_appearance_model_bits) - 1);
	appearance->emblem_foreground = (byte)bitstream_read_number(stream, k_emblem_index_bits);
	appearance->emblem_background = (byte)bitstream_read_number(stream, k_emblem_index_bits);
	appearance->emblem_flags = (byte)bitstream_read_number(stream, k_emblem_flag_bits);
	return player_appearance_is_valid(appearance);
}

// The layout of s_player_properties with signed levels, so that a level of NONE survives a round trip, and with typed
// members for the clan ID and the clan name.
struct s_player_message_properties
{
	word name[k_session_player_name_length];
	s_player_appearance appearance;
	word clan_name[k_clan_name_length];
	s_message_identity clan_id;
	char team;
	byte handicap;
	char displayed_level;
	char highest_level;
	char has_reached_betrayal_limit;
	char access_level;
	byte unused_before_hopper_index[2];
	long hopper_index;
	short adjusted_level;
	short hopper_level;
	long hopper_rating;
};
CHECK_SIZE(s_player_message_properties, sizeof(s_player_properties));
CHECK_OFFSET(s_player_message_properties, clan_id, offsetof(s_player_properties, clan_id));
CHECK_OFFSET(s_player_message_properties, team, offsetof(s_player_properties, team));
CHECK_OFFSET(s_player_message_properties, handicap, offsetof(s_player_properties, handicap));
CHECK_OFFSET(s_player_message_properties, hopper_rating, offsetof(s_player_properties, hopper_rating));

// Reads a player's properties and returns true if the values are valid.
// Only the appearance can fail. The string reader ends every name, and the team and the access level cannot leave
// their ranges in so few bits. If the name fills the buffer without a zero, the reader replaces the last character
// with zero and sets the stream's error flag. A read past the end can supply a zero without setting that flag.
// The message that contains the properties checks the flag and the overflow, even after a true result.
// A missing clan ID clears both clan fields. Missing playlist and rating values become NONE.
// @retail 0x7ca70
byte player_properties_decode(s_bitstream *stream, void *destination)
{
	s_player_message_properties *properties = (s_player_message_properties *)destination;
	read_word_string(stream, properties->name, k_session_player_name_length);
	bool appearance_valid = player_appearance_decode(stream, &properties->appearance);
	if (bitstream_read_flag(stream))
	{
		bitstream_read_buffer(stream, &properties->clan_id, k_user_id_bits);
		bitstream_read_wide_string(stream, properties->clan_name, k_clan_name_length);
	}
	else
	{
		memset(&properties->clan_id, 0, sizeof(properties->clan_id));
		memset(properties->clan_name, 0, sizeof(properties->clan_name));
	}

	if (bitstream_read_flag(stream))
		properties->team = (char)bitstream_read_number(stream, k_player_team_bits);
	else
		properties->team = NONE;
	if (bitstream_read_flag(stream))
		properties->displayed_level = (char)bitstream_read_number(stream, k_hopper_level_bits);
	else
		properties->displayed_level = NONE;
	if (bitstream_read_flag(stream))
		properties->highest_level = (char)bitstream_read_number(stream, k_hopper_level_bits);
	else
		properties->highest_level = NONE;

	// Only a player with a playlist can send levels and a rating for it.
	if (bitstream_read_flag(stream))
	{
		properties->hopper_index = bitstream_read_number(stream, k_payload_hopper_index_bits);
		if (bitstream_read_flag(stream))
			properties->adjusted_level = (short)bitstream_read_number(stream, k_hopper_level_bits);
		else
			properties->adjusted_level = NONE;
		if (bitstream_read_flag(stream))
			properties->hopper_level = (short)bitstream_read_number(stream, k_hopper_level_bits);
		else
			properties->hopper_level = NONE;
		if (bitstream_read_flag(stream))
			properties->hopper_rating = bitstream_read_number(stream, k_hopper_rating_bits);
		else
			properties->hopper_rating = NONE;
	}
	else
	{
		properties->hopper_index = NONE;
		properties->hopper_level = NONE;
		properties->adjusted_level = NONE;
		properties->hopper_rating = NONE;
	}

	properties->handicap = (byte)bitstream_read_number(stream, k_player_handicap_bits);
	properties->has_reached_betrayal_limit = bitstream_read_flag(stream) != 0;
	properties->access_level = (char)bitstream_read_number(stream, k_player_access_level_bits);
	if (wcslen((const wchar_t *)properties->name) < k_session_player_name_length && appearance_valid &&
		(properties->team == NONE || (properties->team >= 0 && properties->team < (1 << k_player_team_bits))) &&
		properties->access_level >= 0 && properties->access_level < k_player_access_level_count)
		return true;
	return false;
}

// Returns true if the flag for local addresses, protocol, builds, player and slot counts, party and team size masks
// and playlist index are in range. The flag is uses_local_transport. A machine that joins the match takes it as the
// uses_local_addresses of the session. Either build number may be NONE. Each count is checked separately.
// session_search_result_allowed checks protocol and build compatibility later.
// @retail 0x7da60
bool matchmaking_session_is_valid(const s_session_description_payload *description)
{
	if (description && description->uses_local_transport >= 0 &&
		description->uses_local_transport < 2 &&
		description->protocol >= 0 && description->protocol < k_network_session_protocol + 1 &&
		(description->build == NONE || (description->build > 0 && description->build <= k_session_description_maximum_build)) &&
		(description->compatible_build == NONE || (description->compatible_build > 0 &&
			description->compatible_build <= k_session_description_maximum_build)) &&
		description->public_player_count >= 0 && description->public_player_count <= MAXIMUM_PLAYERS_PER_SESSION &&
		description->private_player_count >= 0 && description->private_player_count <= MAXIMUM_PLAYERS_PER_SESSION &&
		description->open_public_slot_count >= 0 && description->open_public_slot_count <= MAXIMUM_PLAYERS_PER_SESSION &&
		description->available_slot_count >= 0 && description->available_slot_count <= MAXIMUM_PLAYERS_PER_SESSION &&
		description->party_size_mask < 1 << MAXIMUM_PLAYERS_PER_SESSION &&
		description->team_size_mask < 1 << MAXIMUM_PLAYERS_PER_SESSION &&
		description->hopper_index >= 0 && description->hopper_index < k_matchmaking_hopper_count)
		return true;
	return false;
}

// Reads the host's matchmaking probe reply and returns true if it is complete and valid.
// If the roster fails the host's check (matchmaking_session_rate_players), the host sends zeros for the bandwidth of
// the best host candidate, the player and slot counts, the size masks, the levels and the number of clan IDs.
// A four-bit count gives the number of clan IDs that follow, zero outside clan matches.
// The search excludes matches that already contain the searching party's clan.
// @retail 0x7df00
bool matchmaking_session_decode(s_bitstream *stream, s_session_description_payload *description)
{
	description->version = (short)bitstream_read_number(stream, k_description_version_bits);
	description->uses_local_transport = (short)bitstream_read_number(stream, k_description_local_key_bits);
	description->protocol = bitstream_read_number(stream, k_description_protocol_bits);
	description->build = bitstream_read_number(stream, k_description_build_bits) - 1;
	description->compatible_build = bitstream_read_number(stream, k_description_build_bits) - 1;
	description->language = bitstream_read_number(stream, k_language_bits);
	bitstream_read_buffer(stream, description->session_id, k_session_id_bits);
	bitstream_read_buffer(stream, description->session_key, k_session_key_bits);
	bitstream_read_buffer(stream, description->host_address, k_member_identity_bits);
	bitstream_read_buffer(stream, &description->host_downstream_bandwidth, k_long_bits);
	bitstream_read_buffer(stream, &description->host_upstream_bandwidth, k_long_bits);

	description->public_player_count = bitstream_read_number(stream, k_session_count_bits);
	description->private_player_count = bitstream_read_number(stream, k_session_count_bits);
	description->open_public_slot_count = bitstream_read_number(stream, k_session_count_bits);
	description->available_slot_count = bitstream_read_number(stream, k_session_count_bits);
	description->party_size_mask = bitstream_read_number(stream, k_session_mask_bits);
	description->team_size_mask = bitstream_read_number(stream, k_session_mask_bits);

	description->hopper_index = bitstream_read_number(stream, k_payload_hopper_index_bits);
	bitstream_read_buffer(stream, &description->elapsed_time, k_long_bits);
	description->average_level = bitstream_read_number(stream, k_hopper_level_bits);
	description->maximum_level = bitstream_read_number(stream, k_hopper_level_bits);
	description->minimum_level = bitstream_read_number(stream, k_hopper_level_bits);
	description->adjusted_minimum_level = bitstream_read_number(stream, k_hopper_level_bits);

	description->group_count = bitstream_read_number(stream, k_payload_group_count_bits);
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if (i < description->group_count)
			bitstream_read_buffer(stream, description->identities[i], k_user_id_bits);
		else
			memset(description->identities[i], 0, sizeof(description->identities[i]));
	}
	if (!stream_overflowed(stream) && matchmaking_session_is_valid(description))
		return true;
	return false;
}

// Reads the host's description of its match from the bytes of a probe reply and returns true if it is complete and valid.
// The search ignores a host whose reply is empty, cut short or invalid.
// @retail 0x7e080
bool matchmaking_session_decode_buffer(const byte *reply, long reply_size, s_session_description_payload *description)
{
	bool result = false;
	if (reply_size > 0 && reply)
	{
		s_bitstream stream;
		stream.byte_alignment = k_qos_reply_byte_alignment;
		stream_set_buffer(&stream, reply, reply_size);
		bitstream_begin_reading(&stream);
		// The decoder has already checked the stream. The original checks it again here.
		result = matchmaking_session_decode(&stream, description) &&
			stream.bit_position <= (stream.size_in_bytes << k_bits_per_byte_shift) && !stream.error;
	}
	return result;
}

/* The clan ID in the properties that the host assigned to a player. The roster keeps those properties as bytes. */
#define ASSIGNED_CLAN_ID(block, index) \
	(((const s_player_message_properties *)(block)->players[index].assigned_properties)->clan_id)

// Returns true if the party has at least one player and all players have the same nonzero clan ID.
// On success, it copies the ID to common_clan_id if supplied. On failure, it leaves common_clan_id unchanged.
// The two optional flags report missing and conflicting IDs independently.
// @retail 0x7ed20
bool session_players_share_clan(const s_network_session_membership *membership, s_message_identity *common_clan_id,
	bool *missing_out, bool *different_out)
{
	bool found = false;
	bool missing = false;
	bool different = false;
	s_message_identity first_clan_id;
	dword player_mask = membership->player_mask;
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if (player_mask & (1 << i))
		{
			if (memcmp(&ASSIGNED_CLAN_ID(membership, i), g_network_empty_identifier, sizeof(first_clan_id)) != 0)
			{
				if (found)
				{
					if (memcmp(&first_clan_id, &ASSIGNED_CLAN_ID(membership, i), sizeof(first_clan_id)) != 0)
						different = true;
				}
				else
				{
					first_clan_id = ASSIGNED_CLAN_ID(membership, i);
					found = true;
				}
			}
			else
				missing = true;
		}
	}
	bool result = found && !missing && !different;
	if (missing_out)
		*missing_out = missing;
	if (different_out)
		*different_out = different;
	if (result && common_clan_id)
		*common_clan_id = first_clan_id;
	return result;
}

#undef ASSIGNED_CLAN_ID

// Writes the player's colors, model and emblem. Adding one to the colors and the model encodes NONE as zero.
// @retail 0x7ee10
void player_appearance_encode(s_bitstream *stream, const s_player_appearance *appearance)
{
	stream_write_checked(stream, appearance->colors[0] + 1, k_appearance_color_bits);
	stream_write_checked(stream, appearance->colors[1] + 1, k_appearance_color_bits);
	stream_write_checked(stream, appearance->colors[2] + 1, k_appearance_color_bits);
	stream_write_checked(stream, appearance->colors[3] + 1, k_appearance_color_bits);
	stream_write_checked(stream, appearance->model + 1, k_appearance_model_bits);
	stream_write_checked(stream, appearance->emblem_foreground, k_emblem_index_bits);
	stream_write_checked(stream, appearance->emblem_background, k_emblem_index_bits);
	stream_write_checked(stream, appearance->emblem_flags, k_emblem_flag_bits);
}

/* Copies this console's own network address, as an XNADDR, as an IPv4 address or both, and returns whether it has one.
   While the transport runs, this first looks the address up if it is not known yet.
   The console can have a title address while its IPv4 address remains zero. */
// @retail 0x7aaa0
bool transport_get_title_address(XNADDR *xnaddr, s_network_address_and_port *address)
{
	if (g_transport_globals.initialized && g_transport_globals.started)
		transport_title_address_update();
	if (xnaddr)
		*xnaddr = (*(XNADDR *)g_transport_and_bandwidth_globals.title_xnet_address);
	if (address)
		*address = g_transport_and_bandwidth_globals.title_ip_address;
	return g_transport_and_bandwidth_globals.has_own_address;
}

// Tells what the member best placed to host could carry: its download and upload rates and the number of players that the
// upload rate supports, never less than the configured minimum. host_out gets its index. This makes nobody the host, and
// no caller asks for the index. Each output may be NULL.
// The current host is the default, even if it fails the tests below. Without one (NONE) the result can be NONE too.
// A replacement must reach every member, meet both bandwidth minimums and beat the best upload rate so far by the
// configured margin. A configuration that restricts strict NATs also rules out the members behind one. A NAT (network
// address translation) is a router that hides the machines behind it. A strict one lets few others reach them.
// @retail 0x7e100
void network_session_estimate_hosting_capacity(long current_host, const s_network_session_membership *membership,
	long *host_out, long *download_out, long *upload_out, long *player_limit_out)
{
	long best_host = NONE;
	long best_download = 0;
	long best_upload = 0;
	if (current_host != NONE)
	{
		best_host = current_host;
		best_download = membership->members[current_host].properties.downstream_bandwidth;
		best_upload = membership->members[current_host].properties.estimated_bandwidth;
	}

	long member_count = membership->member_count;
	for (long i = 0; i < member_count; i++)
	{
		const s_session_member *member = &membership->members[i];
		// The first word of member_latency is a mask of the machines that the member can reach: itself and the peers
		// with probe results. A full mask covers the roster. The cast is there because the session stores the words as
		// bytes.
		if ((!g_network_configuration.is_strict_nat_restricted ||
			member->properties.address_translation_mode != _online_nat_type_strict) &&
			member->properties.downstream_bandwidth >= g_network_configuration.minimum_host_download &&
			member->properties.estimated_bandwidth >= g_network_configuration.minimum_host_upload &&
			((const dword *)member->properties.member_latency)[_reachable_member_mask] ==
				(dword)((1 << member_count) - 1) &&
			member->properties.estimated_bandwidth >= best_upload + g_network_configuration.host_bandwidth_margin)
		{
			best_host = i;
			best_download = member->properties.downstream_bandwidth;
			best_upload = member->properties.estimated_bandwidth;
		}
	}

	// Find the largest player count the chosen upload rate supports.
	long player_limit = 0;
	for (long j = MAXIMUM_PLAYERS_PER_SESSION; j > 0; j--)
	{
		if (best_upload >= g_network_configuration.player_bandwidth_thresholds[j])
		{
			player_limit = j;
			break;
		}
	}
	if (player_limit <= g_network_configuration.minimum_host_player_count)
		player_limit = g_network_configuration.minimum_host_player_count;

	if (host_out)
		*host_out = best_host;
	if (download_out)
		*download_out = best_download;
	if (upload_out)
		*upload_out = best_upload;
	if (player_limit_out)
		*player_limit_out = player_limit;
}

// Writes the host's description of its match, which goes out with the reply to a matchmaking probe.
// party_size_mask has a bit for each party size the host advertises, starting at one player. team_size_mask has the
// same bits while the match still needs party teams. Such a size can exceed the open slots.
// The host checks capacity again if the requesting machine is not already a member.
// elapsed_time is the age of the session in seconds.
// @retail 0x7db10
void matchmaking_session_encode(s_bitstream *stream, const s_session_description_payload *description)
{
	stream_write_checked(stream, description->version, k_description_version_bits);
	stream_write_checked(stream, description->uses_local_transport, k_description_local_key_bits);
	stream_write_checked(stream, description->protocol, k_description_protocol_bits);
	stream_write_checked(stream, description->build + 1, k_description_build_bits);
	stream_write_checked(stream, description->compatible_build + 1, k_description_build_bits);
	stream_write_checked(stream, description->language, k_language_bits);
	bitstream_write_buffer(stream, description->session_id, k_session_id_bits);
	bitstream_write_buffer(stream, description->session_key, k_session_key_bits);
	bitstream_write_buffer(stream, description->host_address, k_member_identity_bits);
	bitstream_write_buffer(stream, &description->host_downstream_bandwidth, k_long_bits);
	bitstream_write_buffer(stream, &description->host_upstream_bandwidth, k_long_bits);

	stream_write_checked(stream, description->public_player_count, k_session_count_bits);
	stream_write_checked(stream, description->private_player_count, k_session_count_bits);
	stream_write_checked(stream, description->open_public_slot_count, k_session_count_bits);
	stream_write_checked(stream, description->available_slot_count, k_session_count_bits);
	stream_write_checked(stream, description->party_size_mask, k_session_mask_bits);
	stream_write_checked(stream, description->team_size_mask, k_session_mask_bits);

	stream_write_checked(stream, description->hopper_index, k_payload_hopper_index_bits);
	bitstream_write_buffer(stream, &description->elapsed_time, k_long_bits);
	stream_write_checked(stream, description->average_level, k_hopper_level_bits);
	stream_write_checked(stream, description->maximum_level, k_hopper_level_bits);
	stream_write_checked(stream, description->minimum_level, k_hopper_level_bits);
	stream_write_checked(stream, description->adjusted_minimum_level, k_hopper_level_bits);

	stream_write_checked(stream, description->group_count, k_payload_group_count_bits);
	for (long i = 0; i < description->group_count; i++)
		bitstream_write_buffer(stream, description->identities[i], k_user_id_bits);
}

/* Reads a number written by STREAM_WRITE_RANGE with the same maximum. It takes the bits from the local called stream. */
#define STREAM_READ_RANGE(destination, type, maximum) \
	{ \
		long bits = 0; \
		do \
		{ \
			bits++; \
		} \
		while (((1 << bits) - 1) < (maximum)); \
		(destination) = (type)bitstream_read_number(stream, bits); \
	}

// Reads the game variant and returns true for an inactive type or a recognized type whose settings
// pass validation. An inactive type clears the variant. An unrecognized type fails the read.
// Validation uses a copy. The message buffer starts cleared, so fields absent from the stream,
// including reserved_zero, stay zero for active variants. The caller checks for stream overflow.
// @retail 0x7d520
bool game_variant_decode(s_bitstream *stream, void *variant_data)
{
	bool result = true;
	s_game_variant *variant = (s_game_variant *)variant_data;
	variant->engine_type = bitstream_read_number(stream, k_engine_type_bits);
	if (variant->engine_type != _match_engine_inactive)
	{
		// The name and the index of the preset's description. Zero stands for NONE.
		variant->flags = (word)bitstream_read_number(stream, k_variant_header_flag_bits);
		bitstream_read_wide_string(stream, (word *)variant->name, k_variant_name_capacity);
		variant->preset_text_index = (char)(bitstream_read_number(stream, k_variant_text_index_bits) - 1);

		// Round limits, lives and team rules apply across game types.
		variant->rule_flags = (dword)bitstream_read_number(stream, k_variant_rule_flag_bits);
		STREAM_READ_RANGE(variant->round_limit, dword, k_variant_max_round_limit);
		variant->score_limit = (dword)bitstream_read_number(stream, k_variant_number_bits);
		variant->round_time_limit = (dword)bitstream_read_number(stream, k_variant_number_bits);
		STREAM_READ_RANGE(variant->menu_setting_0e, dword, k_highest_encoded_setting_0e);
		STREAM_READ_RANGE(variant->menu_setting_0f, dword, k_variant_setting_0f_limit);
		STREAM_READ_RANGE(variant->living_player_limit, dword, k_variant_player_limit);
		variant->starting_lives = (dword)bitstream_read_number(stream, k_variant_number_bits);
		variant->respawn_time = (dword)bitstream_read_number(stream, k_variant_number_bits);
		variant->suicide_penalty_time = (dword)bitstream_read_number(stream, k_variant_number_bits);
		STREAM_READ_RANGE(variant->shield_mode, dword, k_variant_max_shield_mode);
		STREAM_READ_RANGE(variant->team_scoring, dword, k_variant_max_team_scoring);
		STREAM_READ_RANGE(variant->team_respawn_mode, dword, k_variant_max_team_respawn_mode);
		variant->betrayal_penalty_time = (dword)bitstream_read_number(stream, k_variant_number_bits);
		STREAM_READ_RANGE(variant->team_limit, dword, k_variant_team_limit);

		// The map gives each vehicle placement a kind from 1 through 7, which selects one of the seven choices below.
		// A choice of zero keeps the map's own vehicle. The highest choice depends on the kind.
		STREAM_READ_RANGE(variant->vehicle_respawn_rate, char, k_variant_max_respawn_rate);
		STREAM_READ_RANGE(variant->first_vehicle_choice, char, k_variant_max_vehicle_choice_1_2);
		STREAM_READ_RANGE(variant->second_vehicle_choice, char, k_variant_max_vehicle_choice_1_2);
		STREAM_READ_RANGE(variant->third_vehicle_choice, char, k_variant_max_vehicle_choice_3_5);
		STREAM_READ_RANGE(variant->fourth_vehicle_choice, char, k_variant_max_vehicle_choice_3_5);
		STREAM_READ_RANGE(variant->fifth_vehicle_choice, char, k_variant_max_vehicle_choice_3_5);
		STREAM_READ_RANGE(variant->sixth_vehicle_choice, char, k_variant_max_vehicle_choice_6_7);
		STREAM_READ_RANGE(variant->seventh_vehicle_choice, char, k_variant_max_vehicle_choice_6_7);

		STREAM_READ_RANGE(variant->map_pickup_palette, char, k_variant_max_pickup_palette);
		STREAM_READ_RANGE(variant->weapon_respawn_rate, char, k_variant_max_respawn_rate);
		STREAM_READ_RANGE(variant->primary_starting_weapon, char, k_variant_max_starting_weapon);
		STREAM_READ_RANGE(variant->secondary_starting_weapon, char, k_variant_max_starting_weapon);

		// Only the selected game type uses the last fields of the variant.
		switch (variant->engine_type)
		{
		// After the two bomb timers, Assault goes on into the settings that it shares with Capture the Flag.
		case _match_engine_assault:
			variant->flag.bomb_arming_time = (short)bitstream_read_number(stream, k_variant_number_bits);
			variant->flag.bomb_fuse_time = (short)bitstream_read_number(stream, k_variant_number_bits);
		case _match_engine_capture_the_flag:
			variant->flag.flags = (dword)bitstream_read_number(stream, k_variant_flag_mode_bits);
			variant->flag.reset_time = (dword)bitstream_read_number(stream, k_variant_number_bits);
			STREAM_READ_RANGE(variant->flag.carrier_speed, dword, k_variant_max_speed);
			STREAM_READ_RANGE(variant->flag.carrier_damage, dword, k_variant_max_carrier_damage);
			STREAM_READ_RANGE(variant->flag.marker_mode, dword, k_variant_max_marker_mode);
			STREAM_READ_RANGE(variant->flag.objective_mode, dword, k_variant_max_objective_mode);
			break;
		case _match_engine_slayer:
			variant->engine_flags = (dword)bitstream_read_number(stream, k_variant_slayer_flag_bits);
			break;
		case _match_engine_oddball:
			variant->ball.flags = (dword)bitstream_read_number(stream, k_variant_ball_flag_bits);
			STREAM_READ_RANGE(variant->ball.ball_count, short, k_variant_max_balls);
			STREAM_READ_RANGE(variant->ball.carrier_damage, short, k_variant_max_carrier_damage);
			STREAM_READ_RANGE(variant->ball.carrier_speed, short, k_variant_max_speed);
			STREAM_READ_RANGE(variant->ball.marker_mode, short, k_variant_max_marker_mode);
			break;
		// King and Juggernaut share a field for the hill move interval or the Juggernaut's speed.
		case _match_engine_king_of_the_hill:
			variant->king.flags = (dword)bitstream_read_number(stream, k_variant_king_flag_bits);
			variant->king.mode_parameter = (short)bitstream_read_number(stream, k_variant_number_bits);
			break;
		case _match_engine_juggernaut:
			variant->king.flags = (dword)bitstream_read_number(stream, k_variant_juggernaut_flag_bits);
			STREAM_READ_RANGE(variant->king.mode_parameter, short, k_variant_max_speed);
			break;
		case _match_engine_territories:
			STREAM_READ_RANGE(variant->territories.territory_count, short, k_variant_max_territories);
			variant->territories.neutralization_time = (short)bitstream_read_number(stream, k_variant_number_bits);
			variant->territories.capture_time = (short)bitstream_read_number(stream, k_variant_number_bits);
			break;
		default:
			result = false;
			break;
		}

		// Validate a copy so a reset to Slayer defaults leaves the received settings intact.
		if (result)
		{
			s_game_variant checked;
			memcpy(&checked, variant, sizeof(checked));
			result = game_variant_validate_or_reset(&checked);
		}
	}
	else
		memset(variant, 0, sizeof(s_game_variant));
	return result;
}

#undef STREAM_READ_RANGE

// Writes a player's properties to the bit stream. The clan name travels only with a clan ID.
// A bit tells whether the player has a playlist. With one, the level in it (hopper_level), the level used for matching
// (adjusted_level) and the rating can each be absent.
// @retail 0x7c5a0
void player_properties_encode(s_bitstream *stream, const void *source)
{
	const s_player_message_properties *properties = (const s_player_message_properties *)source;
	// A player's name and appearance always travel together.
	for (long i = 0; i < k_session_player_name_length; i++)
	{
		word character = properties->name[i];
		bitstream_write_number(stream, character, k_stream_word_bits);
		if (!character)
			break;
	}
	player_appearance_encode(stream, &properties->appearance);

	bool has_clan = memcmp(&properties->clan_id, g_network_empty_identifier, sizeof(properties->clan_id)) != 0;
	stream_write_bit(stream, has_clan);
	if (has_clan)
	{
		bitstream_write_buffer(stream, &properties->clan_id, k_user_id_bits);
		for (long i = 0; i < k_clan_name_length; i++)
		{
			word character = properties->clan_name[i];
			bitstream_write_number(stream, character, k_stream_word_bits);
			if (!character)
				break;
		}
	}

	// The team and both levels can travel without a selected playlist.
	stream_write_bit(stream, properties->team != NONE);
	if (properties->team != NONE)
		stream_write_checked(stream, properties->team, k_player_team_bits);
	stream_write_bit(stream, properties->displayed_level != NONE);
	if (properties->displayed_level != NONE)
		stream_write_checked(stream, properties->displayed_level, k_hopper_level_bits);
	stream_write_bit(stream, properties->highest_level != NONE);
	if (properties->highest_level != NONE)
		stream_write_checked(stream, properties->highest_level, k_hopper_level_bits);

	stream_write_bit(stream, properties->hopper_index != NONE);
	if (properties->hopper_index != NONE)
	{
		stream_write_checked(stream, properties->hopper_index, k_payload_hopper_index_bits);
		stream_write_bit(stream, properties->adjusted_level != NONE);
		if (properties->adjusted_level != NONE)
			stream_write_checked(stream, properties->adjusted_level, k_hopper_level_bits);
		stream_write_bit(stream, properties->hopper_level != NONE);
		if (properties->hopper_level != NONE)
			stream_write_checked(stream, properties->hopper_level, k_hopper_level_bits);
		stream_write_bit(stream, properties->hopper_rating != NONE);
		if (properties->hopper_rating != NONE)
			stream_write_checked(stream, properties->hopper_rating, k_hopper_rating_bits);
	}

	stream_write_checked(stream, (char)properties->handicap, k_player_handicap_bits);
	// The original tests the stored byte as a signed value.
	stream_write_bit(stream, properties->has_reached_betrayal_limit > 0);
	stream_write_checked(stream, properties->access_level, k_player_access_level_bits);
}

// Gives by how many players the last party team on the roster may outnumber the first. A party team is a party
// within the playlist's size limits for that role. Smaller parties can join it on the same team.
// A playlist without party teams gives zero.
static inline long matchmaking_hopper_maximum_party_team_spread(s_matchmaking_hopper *hopper)
{
	long result = 0;
	if (hopper->type == _matchmaking_hopper_type_teams_party_of_team)
	{
		result = hopper->teams.maximum_imbalance;
	}
	else if (hopper->type == _matchmaking_hopper_type_teams_party_limits && hopper->teams.party_team_limits)
	{
		result = hopper->teams.party_team_spread;
	}
	return result;
}

// Returns the level at which the player is matched, or NONE if the player's level is unknown.
// A player far below the best one in the party is matched above their own level, at the lowest level that can still play
// with the best one's. matchmaking_hopper_lowest_matched_level walks down from the best one's level.
// It stops at zero or just above the first incompatible level. The playlist with index zero leaves every level as it
// is.
// This is the inline form of session_summary_get_adjusted_level for the original compiler.
static inline long adjusted_player_level(s_session_summary *summary, long player_index, long hopper_index)
{
	// Keep the separate pointer for the original compiler's inline expansion.
	const s_session_summary *roster = summary;
	long level = roster->hopper_levels[player_index];
	long result = level;
	if (level != NONE)
	{
		s_matchmaking_hopper *hopper = matchmaking_hopper_at(hopper_index);
		if (hopper_index)
		{
			long highest = session_summary_get_party_highest_level(summary, roster->party_indices[player_index]);
			if (highest != NONE)
				// The repeated lookup matches the original code.
				result = level > matchmaking_hopper_lowest_matched_level(highest, hopper) ?
					level : matchmaking_hopper_lowest_matched_level(highest, hopper);
		}
	}
	return result;
}

// Checks the players of a match against its playlist, works out which party sizes may still join and returns true if the
// roster passes. After a failed check, out can be incomplete.
// out receives the levels of the players and of their parties, the imbalance of the teams and two masks of party sizes,
// in which bit zero stands for one player. add_mask lists the sizes the host advertises. group_mask has the same sizes,
// but only while the match still needs more parties in the playlist's size range for party teams.
// Each party needs a player who is not a guest, or its average level divides by zero.
// @retail 0x7e210
bool matchmaking_session_rate_players(c_network_game_session *session, s_matchmaking_ratings *out)
{
	// Check the roster against the session capacity and the playlist's player limits.
	long hopper_index = session->get_hopper_index();
	s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
	const s_session_summary *summary = (const s_session_summary *)session_get_roster_summary(session);
	long capacity = network_session_get_maximum_players(session);
	bool result = true;
	memset(out, 0, sizeof(*out));
	long player_count = summary ? summary->player_count : 0;
	if (!summary || player_count > capacity)
		result = false;

	// The nested tests and the party loop match the original code.
	// The playlist minimum applies to capacity. The roster can still be short of players.
	if (result)
	{
		if (!hopper)
			result = false;
		else if (capacity > matchmaking_hopper_get_player_capacity(hopper))
			result = false;
		else if (capacity < matchmaking_hopper_get_minimum_players(hopper))
			result = false;
	}
	if (result)
	{
		// Clan matches require a clan ID for every party.
		if (hopper->type == _matchmaking_hopper_type_teams_party_of_team)
		{
			for (long i = 0; i < summary->party_count; i++)
			{
				if (memcmp(&summary->party_clan_ids[i], g_network_empty_identifier,
					sizeof(summary->party_clan_ids[i])) == 0)
					result = false;
			}
		}
		if (result)
		{
			// The summary lists players and parties separately. The loop below takes the players, and the loop after
			// it takes the parties. The average, minimum and
			// maximum use their levels in the playlist (hopper_levels), without the guests.
			// When the match starts, matchmaking_assign_teams looks up each player here by ID and assigns the level in
			// the playlist and the adjusted one. A player who is not listed gets NONE for both.
			long open_slots = capacity - player_count;
			bool needs_more_party_teams = false;
			// The average, minimum and maximum are first set to NONE to match the original's code.
			out->average = out->minimum = out->maximum = NONE;
			out->player_count = summary->player_count;
			out->rated_count = 0;
			out->maximum = 0;
			out->minimum = k_matchmaking_hopper_maximum_level;
			out->average = 0;
			for (long i = 0; i < out->player_count; i++)
			{
				long level = summary->hopper_levels[i];
				// The ratings copy player and clan IDs as three 32-bit words per Xbox user ID (XUID).
				// Both guest tests read the flags from the copy to match the original loads.
				out->identities[i] = *(const s_message_identity *)&summary->player_users[i];
				out->party_indices[i] = summary->party_indices[i];
				out->hopper_levels[i] = level;
				out->hopper_ratings[i] = summary->hopper_ratings[i];
				out->adjusted_levels[i] = adjusted_player_level((s_session_summary *)summary, i, hopper_index);
				if (!(((const XUID *)&out->identities[i])->dwUserFlags & k_user_guest_number_mask))
				{
					out->maximum = out->maximum > level ? out->maximum : level;
					out->minimum = out->minimum > level ? level : out->minimum;
					out->average += level;
					out->rated_count++;
				}
			}
			if (out->rated_count == 0)
				out->average = out->minimum = out->maximum = NONE;
			else
				out->average /= out->rated_count;

			// The parties, which the ratings call groups. group_count is their number, group_identities holds their
			// clan IDs, total_counts their sizes and averages their average levels. party_indices gives the party of
			// each player. Guests count in the size of their party but not in its average level.
			s_session_id party_session_ids[MAXIMUM_PLAYERS_PER_SESSION];
			out->group_count = summary->party_count;
			for (long j = 0; j < out->group_count; j++)
			{
				// The original copies the party session IDs here even though the ratings omit them.
				party_session_ids[j] = summary->party_session_ids[j];
				out->averages[j] = out->rated_counts[j] = out->total_counts[j] = 0;
				out->group_identities[j] = *(const s_message_identity *)&summary->party_clan_ids[j];
				for (long k = 0; k < out->player_count; k++)
				{
					if (out->party_indices[k] == j)
					{
						long level = out->hopper_levels[k];
						if (!(((const XUID *)&out->identities[k])->dwUserFlags & k_user_guest_number_mask))
						{
							out->averages[j] += level;
							out->rated_counts[j]++;
						}
						out->total_counts[j]++;
					}
				}
				// The original tests the array address instead of this party's count.
				// A party with only guests therefore divides by zero.
				if (!out->rated_counts)
					out->averages[j] = NONE;
				else
					out->averages[j] /= out->rated_counts[j];
			}

			// How many parties, and further below how many party teams, there are of each size. The original fills
			// both tables, but nothing reads them.
			long parties_by_size[MAXIMUM_PLAYERS_PER_SESSION];
			long party = 0;
			memset(parties_by_size, 0, sizeof(parties_by_size));
			while (party < out->group_count)
			{
				parties_by_size[out->total_counts[party] - 1]++;
				party++;
			}

			// In a playlist with party teams, each party of the right size is one. There must not be more of them than
			// teams, and the last must not outnumber the first by more than the playlist allows.
			long last_party_team_size = NONE;
			long first_party_team_size = NONE;
			long spread = 0;
			long party_team_count = 0;
			long party_teams_by_size[MAXIMUM_PLAYERS_PER_SESSION];
			memset(party_teams_by_size, 0, sizeof(party_teams_by_size));
			if (matchmaking_hopper_has_party_teams(hopper))
			{
				for (long k = 0; k < out->group_count; k++)
				{
					long size = out->total_counts[k];
					if (size >= matchmaking_hopper_minimum_party_team(hopper) &&
						size <= matchmaking_hopper_maximum_party_team(hopper))
					{
						party_teams_by_size[size - 1]++;
						party_team_count++;
						if (first_party_team_size == NONE)
							first_party_team_size = size;
						last_party_team_size = size;
						spread = last_party_team_size - first_party_team_size;
					}
				}
				if (spread > matchmaking_hopper_maximum_party_team_spread(hopper))
					result = false;
				if (party_team_count > matchmaking_hopper_get_team_count(hopper))
					result = false;
			}

			// If the roster has a party team, but fewer than the match has teams, only party teams may still join.
			// A size is advertised if it is within the playlist's limits for a party team, if the last party team is
			// not too
			// large for it and if it is not too large for the first. The open slots are not compared, so a size can
			// exceed them. While group_mask is not zero, matchmaking_update_gathering does not start the match.
			out->add_mask = out->group_mask = 0;
			if (matchmaking_hopper_has_party_teams(hopper) && party_team_count > 0 &&
				party_team_count < matchmaking_hopper_get_team_count(hopper))
			{
				needs_more_party_teams = true;
				for (long size = matchmaking_hopper_minimum_party_team(hopper);
					size <= matchmaking_hopper_maximum_party_team(hopper); size++)
				{
					if (last_party_team_size - size <= matchmaking_hopper_maximum_party_team_spread(hopper) &&
						size - first_party_team_size <= matchmaking_hopper_maximum_party_team_spread(hopper))
						out->group_mask |= 1 << (size - 1);
				}
				out->add_mask = out->group_mask;
			}

			// The players are put into teams on trial to see whether they fit and how uneven the teams become. Parties
			// stay together if the playlist limits their size.
			long team_count = NONE;
			long maximum_team_size = NONE;
			if (matchmaking_hopper_has_teams(hopper))
			{
				team_count = matchmaking_hopper_get_team_count(hopper);
				maximum_team_size = capacity / team_count;
			}
			if (matchmaking_hopper_has_teams(hopper))
			{
				bool keep_parties_together = matchmaking_hopper_is_party_limited(hopper);
				if (!balance_teams_by_count(team_count, maximum_team_size, matchmaking_hopper_has_party_teams(hopper),
					matchmaking_hopper_minimum_party_team(hopper), matchmaking_hopper_maximum_party_team(hopper),
					keep_parties_together, out->player_count, out->party_indices, &out->imbalance))
					result = false;
			}
			else
				out->imbalance = 0;

			// The open slots must be enough to make up for an imbalance beyond the playlist's limit. The test is left out
			// only while the match still needs party teams. A roster without any party team has to pass it.
			if (!needs_more_party_teams)
			{
				long excess = out->imbalance <= matchmaking_hopper_get_maximum_imbalance(hopper) ?
					0 : out->imbalance - matchmaking_hopper_get_maximum_imbalance(hopper);
				if (excess > open_slots)
					result = false;
			}

			// The sizes that may join when no party teams are needed. A clan match
			// (_matchmaking_hopper_type_teams_party_of_team) admits none here, since only party teams can join it.
			// Without limits on the party size, every size up to the open slots may join. In a playlist for players alone
			// it is one player at a time. With teams and explicit limits, each size within them has to pass a trial of the
			// balance.
			if (result && !needs_more_party_teams && hopper->type != _matchmaking_hopper_type_teams_party_of_team)
			{
				if (matchmaking_hopper_is_party_limited(hopper))
				{
					if (matchmaking_hopper_has_teams(hopper))
					{
						// Only a playlist with explicit limits gets here, so the minimum is its minimum_party_size. The
						// original has the choice for the other types with teams as well.
						long minimum = hopper->type > _matchmaking_hopper_type_teams ?
							(hopper->type != _matchmaking_hopper_type_teams_party_limits ?
								hopper->teams.minimum_size : hopper->teams.minimum_party_size) : 1;
						long maximum = matchmaking_hopper_maximum_party_size(hopper);
						// At this point the roster has either no party team or one for every team. A party of that size is
						// not admitted in either case, so the sizes end below the smallest party team.
						if (matchmaking_hopper_has_party_teams(hopper))
							maximum = matchmaking_hopper_minimum_party_team(hopper) - 1;
						for (long size = minimum; size <= maximum; size++)
						{
							if (size <= open_slots && balance_teams_can_add(size, team_count, maximum_team_size,
								matchmaking_hopper_has_party_teams(hopper), matchmaking_hopper_minimum_party_team(hopper),
								matchmaking_hopper_maximum_party_team(hopper), true,
								matchmaking_hopper_get_maximum_imbalance(hopper), out->player_count, out->party_indices))
								out->add_mask |= 1 << (size - 1);
						}
					}
					else if (open_slots > 0)
						out->add_mask = k_solo_party_mask;
				}
				else
					out->add_mask = (1 << open_slots) - 1;
			}
		}
	}
	return result;
}
