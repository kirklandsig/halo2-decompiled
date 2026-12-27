// @flags /O2 /arch:SSE /Gr
/* What the session sends to other machines as a stream of bits. Each kind has a writer and a reader:
   game_variant_encode and game_variant_decode for the game rules, player_properties_encode and
   player_properties_decode for a player's profile, matchmaking_session_encode and matchmaking_session_decode
   for the host's reply to a matchmaking probe. matchmaking_session_rate_players finds which party sizes
   can join. network_session_choose_best_host supplies the bandwidth estimates for the reply.
   A member is one machine. A hopper is a matchmaking playlist.
   The functions at the start of the file belong to the transport. They cache addresses, request secure
   connections and manage the pool of quality of service probes, which measure the connection to a host. */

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
	k_qos_alignment_bits = 0,
	k_qos_reply_byte_alignment = 1,
	k_solo_party_mask = 1
};

/* A random identifier must differ from the first eight zero bytes of g_network_empty_identifier. */
const byte *g_transport_zero_identifier = g_network_empty_identifier;

/* The probe pool and the online task list share this virtual memory allocator. */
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

// Looks up this console's own network address and returns true once it has one.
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

// Returns true if the packet's source address can be converted to an XNADDR.
// For a local address, it fills only the IPv4 field and clears the rest.
// For a secure address, XNet supplies the full address and session ID.
// The registry supplies the key and its index. If no entry matches, the conversion still
// succeeds, the key stays zero and the index is NONE.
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

// Requests a secure connection and returns true if the attempt starts.
// Keep the connection request out of line in the original compiler.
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

// Gives the state of a secure connection as an e_transport_connect_status. The cases are the network
// library's own numbers for the states.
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

// Fills the eight bytes of a session ID with random bytes, again if all of them came out zero.
// @retail 0x7ad50
void transport_get_random_identifier(byte *buffer)
{
	do
	{
		transport_get_random_bytes(sizeof(XNKID), buffer);
	}
	while (memcmp(g_transport_zero_identifier, buffer, sizeof(XNKID)) == 0);
}

// Saves the console's six-byte Ethernet address, which the transport keeps separately from its network address.
// @retail 0x7ae70
void transport_store_hardware_address(void)
{
	XNADDR xna;

	memset(&xna, 0, sizeof(xna));
	XNetGetTitleXnAddr(&xna);
	memcpy(g_transport_and_bandwidth_globals.hardware_address, xna.abEnet, sizeof(xna.abEnet));
}

// Allocates the pool of quality of service lookups. Network startup makes the pool available later.
// @retail 0x7b3e0
void qos_attempts_initialize(void)
{
	memset(&g_transport_and_bandwidth_globals.are_qos_attempts_available, 0,
		offsetof(s_transport_and_bandwidth_globals, qos_attempts) + sizeof(g_transport_and_bandwidth_globals.qos_attempts) -
		offsetof(s_transport_and_bandwidth_globals, are_qos_attempts_available));
	g_transport_and_bandwidth_globals.qos_attempts = data_new_inlined("transport qos attempts", k_maximum_qos_lookups,
		sizeof(s_qos_handle), k_qos_alignment_bits, g_memory_virtual_allocator);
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

// The range limits determine how many bits to send. The effects of menu settings 0x0e and 0x0f
// on play are unknown. The stream has room for 3 in setting 0x0e, though
// game_variant_validate_or_reset accepts only 0 through 2.
enum
{
	k_variant_name_flag_bits = 1,
	k_variant_text_index_bits = 7,                 /* an index plus one */
	k_variant_rule_flag_bits = 15,
	k_variant_number_bits = 16,                    /* scores and seconds */
	k_variant_flag_mode_bits = 8,                  /* engine_flags, by game type */
	k_variant_slayer_flag_bits = 3,
	k_variant_ball_flag_bits = 3,
	k_variant_king_flag_bits = 5,
	k_variant_juggernaut_flag_bits = 7,

	k_highest_round_limit = 6,
	k_highest_encoded_setting_0e = 3,
	k_highest_shield_mode = 2,
	k_highest_team_scoring = 2,
	k_highest_team_respawn_mode = 2,
	k_highest_vehicle_respawn_rate = 3,
	k_highest_vehicle_choice_1_to_2 = 7,
	k_highest_vehicle_choice_3_to_5 = 4,
	k_highest_vehicle_choice_6_to_7 = 6,
	k_highest_pickup_palette = 19,
	k_highest_weapon_respawn_rate = 3,
	k_highest_starting_weapon = 20,
	k_highest_carrier_speed = 2,
	k_highest_carrier_damage = 1,
	k_highest_marker_mode = 3,
	k_highest_objective_mode = 2,
	k_highest_ball_count = 3,
	k_highest_juggernaut_speed = 2,
	k_highest_territory_count = 8
};

/* Both ends use the fewest bits that can represent the inclusive maximum. */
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
		// Send the name and preset before the rules.
		stream_write_checked(stream, variant->flags, k_variant_name_flag_bits);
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
		STREAM_WRITE_RANGE(stream, variant->round_limit, k_highest_round_limit);
		stream_write_checked(stream, variant->score_limit, k_variant_number_bits);
		stream_write_checked(stream, variant->round_time_limit, k_variant_number_bits);
		STREAM_WRITE_RANGE(stream, variant->menu_setting_0e, k_highest_encoded_setting_0e);
		STREAM_WRITE_RANGE(stream, variant->menu_setting_0f, k_variant_setting_0f_limit);
		STREAM_WRITE_RANGE(stream, variant->living_player_limit, k_variant_player_limit);
		stream_write_checked(stream, variant->starting_lives, k_variant_number_bits);
		stream_write_checked(stream, variant->respawn_time, k_variant_number_bits);
		stream_write_checked(stream, variant->suicide_penalty_time, k_variant_number_bits);
		STREAM_WRITE_RANGE(stream, variant->shield_mode, k_highest_shield_mode);
		STREAM_WRITE_RANGE(stream, variant->team_scoring, k_highest_team_scoring);
		STREAM_WRITE_RANGE(stream, variant->team_respawn_mode, k_highest_team_respawn_mode);
		stream_write_checked(stream, variant->betrayal_penalty_time, k_variant_number_bits);
		STREAM_WRITE_RANGE(stream, variant->team_limit, k_variant_team_limit);

		// The map supplies vehicle slots with different ranges of replacement choices.
		STREAM_WRITE_RANGE(stream, variant->vehicle_respawn_rate, k_highest_vehicle_respawn_rate);
		STREAM_WRITE_RANGE(stream, variant->first_vehicle_choice, k_highest_vehicle_choice_1_to_2);
		STREAM_WRITE_RANGE(stream, variant->second_vehicle_choice, k_highest_vehicle_choice_1_to_2);
		STREAM_WRITE_RANGE(stream, variant->third_vehicle_choice, k_highest_vehicle_choice_3_to_5);
		STREAM_WRITE_RANGE(stream, variant->fourth_vehicle_choice, k_highest_vehicle_choice_3_to_5);
		STREAM_WRITE_RANGE(stream, variant->fifth_vehicle_choice, k_highest_vehicle_choice_3_to_5);
		STREAM_WRITE_RANGE(stream, variant->sixth_vehicle_choice, k_highest_vehicle_choice_6_to_7);
		STREAM_WRITE_RANGE(stream, variant->seventh_vehicle_choice, k_highest_vehicle_choice_6_to_7);

		STREAM_WRITE_RANGE(stream, variant->map_pickup_palette, k_highest_pickup_palette);
		STREAM_WRITE_RANGE(stream, variant->weapon_respawn_rate, k_highest_weapon_respawn_rate);
		STREAM_WRITE_RANGE(stream, variant->primary_starting_weapon, k_highest_starting_weapon);
		STREAM_WRITE_RANGE(stream, variant->secondary_starting_weapon, k_highest_starting_weapon);

		// Only the selected game type uses the last fields of the variant.
		switch (variant->engine_type)
		{
		// Assault sends the bomb arming and fuse times in seconds before the shared flag settings.
		case _match_engine_assault:
			stream_write_checked(stream, variant->flag.bomb_arming_time, k_variant_number_bits);
			stream_write_checked(stream, variant->flag.bomb_fuse_time, k_variant_number_bits);
		case _match_engine_capture_the_flag:
			stream_write_checked(stream, variant->flag.flags, k_variant_flag_mode_bits);
			stream_write_checked(stream, variant->flag.reset_time, k_variant_number_bits);
			STREAM_WRITE_RANGE(stream, variant->flag.carrier_speed, k_highest_carrier_speed);
			STREAM_WRITE_RANGE(stream, variant->flag.carrier_damage, k_highest_carrier_damage);
			STREAM_WRITE_RANGE(stream, variant->flag.marker_mode, k_highest_marker_mode);
			STREAM_WRITE_RANGE(stream, variant->flag.objective_mode, k_highest_objective_mode);
			return;
		case _match_engine_slayer:
			stream_write_checked(stream, variant->engine_flags, k_variant_slayer_flag_bits);
			break;
		case _match_engine_oddball:
			stream_write_checked(stream, variant->ball.flags, k_variant_ball_flag_bits);
			STREAM_WRITE_RANGE(stream, variant->ball.ball_count, k_highest_ball_count);
			STREAM_WRITE_RANGE(stream, variant->ball.carrier_damage, k_highest_carrier_damage);
			STREAM_WRITE_RANGE(stream, variant->ball.carrier_speed, k_highest_carrier_speed);
			STREAM_WRITE_RANGE(stream, variant->ball.marker_mode, k_highest_marker_mode);
			break;
		// King and Juggernaut share a field for the hill move interval or the Juggernaut's speed.
		case _match_engine_king_of_the_hill:
			stream_write_checked(stream, variant->king.flags, k_variant_king_flag_bits);
			stream_write_checked(stream, variant->king.mode_parameter, k_variant_number_bits);
			return;
		case _match_engine_juggernaut:
			stream_write_checked(stream, variant->king.flags, k_variant_juggernaut_flag_bits);
			STREAM_WRITE_RANGE(stream, variant->king.mode_parameter, k_highest_juggernaut_speed);
			break;
		case _match_engine_territories:
			STREAM_WRITE_RANGE(stream, variant->territories.territory_count, k_highest_territory_count);
			stream_write_checked(stream, variant->territories.neutralization_time, k_variant_number_bits);
			stream_write_checked(stream, variant->territories.capture_time, k_variant_number_bits);
			break;
		default:
			__assume(0);
		}
	}
}

#undef STREAM_WRITE_RANGE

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

// Reads the player's colors, model and emblem and returns true if the appearance is valid.
// A zero color or model code decodes to NONE. The emblem indices and flags use their stored values.
// The enclosing decoder checks for stream overflow.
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

// The codec reads s_player_properties with signed levels so that NONE survives a round trip.
struct s_player_message_properties
{
	word name[k_session_player_name_length];
	s_player_appearance appearance;
	word group_title[k_clan_name_length];
	s_message_identity clan_id;
	char team;
	byte handicap;
	char displayed_level;
	char highest_level;
	char has_reached_betrayal_limit;
	char access_level;
	byte unused_before_matchmaking_list_index[2];
	long matchmaking_list_index;
	short adjusted_level;
	short hopper_level;
	long hopper_rating;
};
CHECK_SIZE(s_player_message_properties, sizeof(s_player_properties));
CHECK_OFFSET(s_player_message_properties, clan_id, offsetof(s_player_properties, clan_id));
CHECK_OFFSET(s_player_message_properties, team, offsetof(s_player_properties, team));
CHECK_OFFSET(s_player_message_properties, handicap, offsetof(s_player_properties, handicap));
CHECK_OFFSET(s_player_message_properties, hopper_rating, offsetof(s_player_properties, hopper_rating));

// Reads a player's properties and returns true if the stored name fits and the appearance, team
// and access level are valid. A missing name terminator truncates the name and sets the stream error.
// The enclosing message checks for that error and for stream overflow.
// An absent clan ID clears both the ID and the clan name. Missing playlist and rating values become NONE.
// @retail 0x7ca70
byte player_properties_decode(s_bitstream *stream, void *destination)
{
	s_player_message_properties *properties = (s_player_message_properties *)destination;
	read_word_string(stream, properties->name, k_session_player_name_length);
	bool appearance_valid = player_appearance_decode(stream, &properties->appearance);
	if (bitstream_read_flag(stream))
	{
		bitstream_read_buffer(stream, &properties->clan_id, k_user_id_bits);
		bitstream_read_wide_string(stream, properties->group_title, k_clan_name_length);
	}
	else
	{
		memset(&properties->clan_id, 0, sizeof(properties->clan_id));
		memset(properties->group_title, 0, sizeof(properties->group_title));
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
		properties->matchmaking_list_index = bitstream_read_number(stream, k_payload_hopper_index_bits);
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
		properties->matchmaking_list_index = NONE;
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

// Returns true if the transport flag, protocol, builds, slot counts, party and team size masks
// and playlist index are in range. Either build number may be NONE. Each slot count is checked separately.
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
		description->matchmaking_list_index >= 0 && description->matchmaking_list_index < k_matchmaking_hopper_count)
		return true;
	return false;
}

// Reads the host's reply to a matchmaking probe and returns true if it is complete and valid. It holds the best
// host candidate's bandwidth, the open slots and the player levels.
// In clan matches the four-bit count gives the number of clan IDs that follow.
// The search uses them to exclude matches that already contain the searching party's clan.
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

	description->matchmaking_list_index = bitstream_read_number(stream, k_payload_hopper_index_bits);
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

// Reads the matchmaking description and returns true if it is valid and fits in the probe reply.
// An empty or truncated reply fails the search check.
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
		result = matchmaking_session_decode(&stream, description) &&
			stream.bit_position <= (stream.size_in_bytes << k_bits_per_byte_shift) && !stream.error;
	}
	return result;
}

#define ASSIGNED_CLAN_ID(block, index) \
	(((const s_player_message_properties *)(block)->players[index].assigned_properties)->clan_id)

// Returns true if the party has at least one player and all players have the same nonzero clan ID.
// On success, it copies the ID to common if supplied. On failure, it leaves common unchanged.
// The two optional flags report missing and conflicting IDs independently.
// @retail 0x7ed20
bool session_players_share_group(const s_network_session_membership *membership, s_message_identity *common,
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
	if (result && common)
		*common = first_clan_id;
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

/* Copies this console's own network address in either form and returns whether it has one.
   While the transport runs, this first tries to fill the cache.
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

// Chooses a host candidate and calculates the player limit from its upload estimate, subject to the configured minimum.
// The current host is the default. A replacement must reach every member, meet both bandwidth minimums
// and improve on the best upload rate by the configured margin. The session can also exclude
// candidates with strict network address translation (NAT).
// @retail 0x7e100
void network_session_choose_best_host(long current_host, const s_network_session_membership *membership,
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
		// The first four bytes of member_latency form a mask of the machines the member can reach.
		// It includes the member itself and peers with probe results, so a full mask covers the roster.
		// The session stores the report as bytes. session_local_users.cpp writes the mask as
		// s_session_member_latency::member_mask.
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

// Writes the host's reply to a matchmaking probe. The host advertises the party and team sizes it can accept.
// Bit zero in either mask represents one player. The session age is in seconds.
// @retail 0x7db10
void matchmaking_session_encode(s_bitstream *stream, const s_session_description_payload *message)
{
	stream_write_checked(stream, message->version, k_description_version_bits);
	stream_write_checked(stream, message->uses_local_transport, k_description_local_key_bits);
	stream_write_checked(stream, message->protocol, k_description_protocol_bits);
	stream_write_checked(stream, message->build + 1, k_description_build_bits);
	stream_write_checked(stream, message->compatible_build + 1, k_description_build_bits);
	stream_write_checked(stream, message->language, k_language_bits);
	bitstream_write_buffer(stream, message->session_id, k_session_id_bits);
	bitstream_write_buffer(stream, message->session_key, k_session_key_bits);
	bitstream_write_buffer(stream, message->host_address, k_member_identity_bits);
	bitstream_write_buffer(stream, &message->host_downstream_bandwidth, k_long_bits);
	bitstream_write_buffer(stream, &message->host_upstream_bandwidth, k_long_bits);

	stream_write_checked(stream, message->public_player_count, k_session_count_bits);
	stream_write_checked(stream, message->private_player_count, k_session_count_bits);
	stream_write_checked(stream, message->open_public_slot_count, k_session_count_bits);
	stream_write_checked(stream, message->available_slot_count, k_session_count_bits);
	stream_write_checked(stream, message->party_size_mask, k_session_mask_bits);
	stream_write_checked(stream, message->team_size_mask, k_session_mask_bits);

	stream_write_checked(stream, message->matchmaking_list_index, k_payload_hopper_index_bits);
	bitstream_write_buffer(stream, &message->elapsed_time, k_long_bits);
	stream_write_checked(stream, message->average_level, k_hopper_level_bits);
	stream_write_checked(stream, message->maximum_level, k_hopper_level_bits);
	stream_write_checked(stream, message->minimum_level, k_hopper_level_bits);
	stream_write_checked(stream, message->adjusted_minimum_level, k_hopper_level_bits);

	stream_write_checked(stream, message->group_count, k_payload_group_count_bits);
	for (long i = 0; i < message->group_count; i++)
		bitstream_write_buffer(stream, message->identities[i], k_user_id_bits);
}

/* Reads a number written by STREAM_WRITE_RANGE with the same maximum. */
#define SESSION_READ_RANGE(destination, type, maximum) \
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
		// Read the name and preset. A zero preset code means NONE.
		variant->flags = (word)bitstream_read_number(stream, k_variant_name_flag_bits);
		bitstream_read_wide_string(stream, (word *)variant->name, k_variant_name_capacity);
		variant->preset_text_index = (char)(bitstream_read_number(stream, k_variant_text_index_bits) - 1);

		// Round limits, lives and team rules apply across game types.
		variant->rule_flags = (dword)bitstream_read_number(stream, k_variant_rule_flag_bits);
		SESSION_READ_RANGE(variant->round_limit, dword, k_highest_round_limit);
		variant->score_limit = (dword)bitstream_read_number(stream, k_variant_number_bits);
		variant->round_time_limit = (dword)bitstream_read_number(stream, k_variant_number_bits);
		SESSION_READ_RANGE(variant->menu_setting_0e, dword, k_highest_encoded_setting_0e);
		SESSION_READ_RANGE(variant->menu_setting_0f, dword, k_variant_setting_0f_limit);
		SESSION_READ_RANGE(variant->living_player_limit, dword, k_variant_player_limit);
		variant->starting_lives = (dword)bitstream_read_number(stream, k_variant_number_bits);
		variant->respawn_time = (dword)bitstream_read_number(stream, k_variant_number_bits);
		variant->suicide_penalty_time = (dword)bitstream_read_number(stream, k_variant_number_bits);
		SESSION_READ_RANGE(variant->shield_mode, dword, k_highest_shield_mode);
		SESSION_READ_RANGE(variant->team_scoring, dword, k_highest_team_scoring);
		SESSION_READ_RANGE(variant->team_respawn_mode, dword, k_highest_team_respawn_mode);
		variant->betrayal_penalty_time = (dword)bitstream_read_number(stream, k_variant_number_bits);
		SESSION_READ_RANGE(variant->team_limit, dword, k_variant_team_limit);

		// The map supplies vehicle slots with different ranges of replacement choices.
		SESSION_READ_RANGE(variant->vehicle_respawn_rate, char, k_highest_vehicle_respawn_rate);
		SESSION_READ_RANGE(variant->first_vehicle_choice, char, k_highest_vehicle_choice_1_to_2);
		SESSION_READ_RANGE(variant->second_vehicle_choice, char, k_highest_vehicle_choice_1_to_2);
		SESSION_READ_RANGE(variant->third_vehicle_choice, char, k_highest_vehicle_choice_3_to_5);
		SESSION_READ_RANGE(variant->fourth_vehicle_choice, char, k_highest_vehicle_choice_3_to_5);
		SESSION_READ_RANGE(variant->fifth_vehicle_choice, char, k_highest_vehicle_choice_3_to_5);
		SESSION_READ_RANGE(variant->sixth_vehicle_choice, char, k_highest_vehicle_choice_6_to_7);
		SESSION_READ_RANGE(variant->seventh_vehicle_choice, char, k_highest_vehicle_choice_6_to_7);

		SESSION_READ_RANGE(variant->map_pickup_palette, char, k_highest_pickup_palette);
		SESSION_READ_RANGE(variant->weapon_respawn_rate, char, k_highest_weapon_respawn_rate);
		SESSION_READ_RANGE(variant->primary_starting_weapon, char, k_highest_starting_weapon);
		SESSION_READ_RANGE(variant->secondary_starting_weapon, char, k_highest_starting_weapon);

		// Only the selected game type uses the last fields of the variant.
		switch (variant->engine_type)
		{
		// After the two bomb timers, Assault uses the Capture the Flag settings.
		case _match_engine_assault:
			variant->flag.bomb_arming_time = (short)bitstream_read_number(stream, k_variant_number_bits);
			variant->flag.bomb_fuse_time = (short)bitstream_read_number(stream, k_variant_number_bits);
		case _match_engine_capture_the_flag:
			variant->flag.flags = (dword)bitstream_read_number(stream, k_variant_flag_mode_bits);
			variant->flag.reset_time = (dword)bitstream_read_number(stream, k_variant_number_bits);
			SESSION_READ_RANGE(variant->flag.carrier_speed, dword, k_highest_carrier_speed);
			SESSION_READ_RANGE(variant->flag.carrier_damage, dword, k_highest_carrier_damage);
			SESSION_READ_RANGE(variant->flag.marker_mode, dword, k_highest_marker_mode);
			SESSION_READ_RANGE(variant->flag.objective_mode, dword, k_highest_objective_mode);
			break;
		case _match_engine_slayer:
			variant->engine_flags = (dword)bitstream_read_number(stream, k_variant_slayer_flag_bits);
			break;
		case _match_engine_oddball:
			variant->ball.flags = (dword)bitstream_read_number(stream, k_variant_ball_flag_bits);
			SESSION_READ_RANGE(variant->ball.ball_count, short, k_highest_ball_count);
			SESSION_READ_RANGE(variant->ball.carrier_damage, short, k_highest_carrier_damage);
			SESSION_READ_RANGE(variant->ball.carrier_speed, short, k_highest_carrier_speed);
			SESSION_READ_RANGE(variant->ball.marker_mode, short, k_highest_marker_mode);
			break;
		// King and Juggernaut share a field for the hill move interval or the Juggernaut's speed.
		case _match_engine_king_of_the_hill:
			variant->king.flags = (dword)bitstream_read_number(stream, k_variant_king_flag_bits);
			variant->king.mode_parameter = (short)bitstream_read_number(stream, k_variant_number_bits);
			break;
		case _match_engine_juggernaut:
			variant->king.flags = (dword)bitstream_read_number(stream, k_variant_juggernaut_flag_bits);
			SESSION_READ_RANGE(variant->king.mode_parameter, short, k_highest_juggernaut_speed);
			break;
		case _match_engine_territories:
			SESSION_READ_RANGE(variant->territories.territory_count, short, k_highest_territory_count);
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

#undef SESSION_READ_RANGE

// Writes a player's properties to the bit stream. The clan name travels only with a clan ID.
// The rated playlist has its own presence bit, and its adjusted level, original level and rating
// can each be absent.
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
			word character = properties->group_title[i];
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

	stream_write_bit(stream, properties->matchmaking_list_index != NONE);
	if (properties->matchmaking_list_index != NONE)
	{
		stream_write_checked(stream, properties->matchmaking_list_index, k_payload_hopper_index_bits);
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

// Gives the playlist's limit on the size difference between parties that each fill a whole team.
// The calculation subtracts the first qualifying party's size from the last one's in roster order.
// The code calls a playlist a hopper.
static inline long ratings_party_spread(s_matchmaking_hopper *hopper)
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

// Returns the level at which the player is matched, or NONE if the level is unknown.
// Playlist index zero leaves levels unchanged. Other playlists raise each known level
// to at least the lowest level that can match the party's highest level.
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

// Returns true if the roster and session capacity pass the playlist's checks.
// Unless more whole teams are needed, open slots must cover any imbalance above the allowed limit.
// It reports the levels of the players and parties and the party sizes that can still join.
// Each party needs a non-guest to avoid division by zero.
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
			// The range and average use the unadjusted levels of non-guests.
			// matchmaking_assign_teams copies both levels into each player's assigned properties.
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

			// Each summary entry is one party. Include guests in its total count but not its level average.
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

			// The original fills party_counts and team_counts even though neither table is read.
			long party_counts[MAXIMUM_PLAYERS_PER_SESSION];
			long party = 0;
			memset(party_counts, 0, sizeof(party_counts));
			while (party < out->group_count)
			{
				party_counts[out->total_counts[party] - 1]++;
				party++;
			}

			long last_team_size = NONE;
			long first_team_size = NONE;
			long spread = 0;
			long party_team_count = 0;
			long team_counts[MAXIMUM_PLAYERS_PER_SESSION];
			memset(team_counts, 0, sizeof(team_counts));
			if (matchmaking_hopper_has_party_teams(hopper))
			{
				for (long k = 0; k < out->group_count; k++)
				{
					long size = out->total_counts[k];
					if (size >= matchmaking_hopper_minimum_party_team(hopper) &&
						size <= matchmaking_hopper_maximum_party_team(hopper))
					{
						team_counts[size - 1]++;
						party_team_count++;
						// The spread uses the first and last qualifying parties.
						if (first_team_size == NONE)
							first_team_size = size;
						last_team_size = size;
						spread = last_team_size - first_team_size;
					}
				}
				if (spread > ratings_party_spread(hopper))
					result = false;
				if (party_team_count > matchmaking_hopper_get_team_count(hopper))
					result = false;
			}

			// When parties fill some but not all teams, advertise only party sizes that can fill a remaining team.
			// A nonzero group_mask keeps matchmaking_update_gathering from starting the match.
			out->add_mask = out->group_mask = 0;
			if (matchmaking_hopper_has_party_teams(hopper) && party_team_count > 0 &&
				party_team_count < matchmaking_hopper_get_team_count(hopper))
			{
				needs_more_party_teams = true;
				for (long size = matchmaking_hopper_minimum_party_team(hopper);
					size <= matchmaking_hopper_maximum_party_team(hopper); size++)
				{
					if (last_team_size - size <= ratings_party_spread(hopper) &&
						size - first_team_size <= ratings_party_spread(hopper))
						out->group_mask |= 1 << (size - 1);
				}
				out->add_mask = out->group_mask;
			}

			// Test team balance, keeping parties together when the playlist requires it.
			long team_count = NONE;
			long team_size = NONE;
			if (matchmaking_hopper_has_teams(hopper))
			{
				team_count = matchmaking_hopper_get_team_count(hopper);
				team_size = capacity / team_count;
			}
			if (matchmaking_hopper_has_teams(hopper))
			{
				bool keep_parties_together = matchmaking_hopper_is_party_limited(hopper);
				if (!balance_teams_by_count(team_count, team_size, matchmaking_hopper_has_party_teams(hopper),
					matchmaking_hopper_minimum_party_team(hopper), matchmaking_hopper_maximum_party_team(hopper),
					keep_parties_together, out->player_count, out->party_indices, &out->imbalance))
					result = false;
			}
			else
				out->imbalance = 0;

			// Unless whole teams are still needed, open slots must cover any excess imbalance.
			if (!needs_more_party_teams)
			{
				long excess = out->imbalance <= matchmaking_hopper_get_maximum_imbalance(hopper) ?
					0 : out->imbalance - matchmaking_hopper_get_maximum_imbalance(hopper);
				if (excess > open_slots)
					result = false;
			}

			// For ordinary openings, advertise fitting party sizes: balance-checked for party-limited teams,
			// solo only for solo playlists, or any size up to open_slots.
			if (result && !needs_more_party_teams && hopper->type != _matchmaking_hopper_type_teams_party_of_team)
			{
				if (matchmaking_hopper_is_party_limited(hopper))
				{
					if (matchmaking_hopper_has_teams(hopper))
					{
						long minimum = hopper->type > _matchmaking_hopper_type_teams ?
							(hopper->type != _matchmaking_hopper_type_teams_party_limits ?
								hopper->teams.minimum_size : hopper->teams.minimum_party_size) : 1;
						long maximum = matchmaking_hopper_maximum_party_size(hopper);
						if (matchmaking_hopper_has_party_teams(hopper))
							maximum = matchmaking_hopper_minimum_party_team(hopper) - 1;
						for (long size = minimum; size <= maximum; size++)
						{
							if (size <= open_slots && balance_teams_can_add(size, team_count, team_size,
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
