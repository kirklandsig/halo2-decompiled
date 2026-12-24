#include "transport_and_player_cache.h"
// @flags /O2 /arch:SSE /Gr
/* NETWORK_SESSION_CODECS.CPP: the transport layer's local address cache, address
   resolution against the XNet key registry, and the QoS handle pool */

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

struct s_xnet_registry_entry
{
	bool valid;
	byte unknown1[7];
	XNKID kid;
	XNKEY key;
};

/* 0x4cf791: the cached title address and the flag for its state */







/* 0x46725c: points at the eight zero bytes of g_network_empty_identifier (globals.h) */
const byte *g_transport_zero_identifier = g_network_empty_identifier;

void qos_release(long handle);
void transport_get_random_bytes(long count, byte *buffer);

/* 0x468758: the allocator the QoS pool and the online tasks
   (online_tasks.cpp) are built through. Retail's .data holds 0x479860. */
extern const void *g_virtual_memory_allocator;
c_data_allocator *g_memory_virtual_allocator = (c_data_allocator *)&g_virtual_memory_allocator;

static __inline dword byte_swap_long(dword v)
{
	return (((v & 0xff0000) | (v >> 16)) >> 8) | (((v << 16) | (v & 0xff00)) << 8);
}

// Reads the title's network address until it is known, and tells whether it is.
// @retail 0x7a9b0
bool transport_title_address_update(void)
{
	if (!g_transport_title_address_resolved)
	{
		XNADDR xna;
		dword flags;

		memset(&g_transport_title_xnet_address, 0, sizeof(g_transport_title_xnet_address));
		memset(&g_transport_title_ip_address, 0, sizeof(g_transport_title_ip_address));

		flags = XNetGetTitleXnAddr(&xna);
		if (flags != XNET_GET_XNADDR_PENDING)
		{
			if (flags != XNET_GET_XNADDR_NONE)
			{
				g_transport_has_own_address = true;
				g_transport_title_xnet_address = xna;
				if (flags & (XNET_GET_XNADDR_STATIC | XNET_GET_XNADDR_DHCP | XNET_GET_XNADDR_PPPOE))
				{
					g_transport_title_ip_address.address_length = k_ipv4_address_length;
					g_transport_title_ip_address.ipv4_address = (((xna.ina.s_addr & 0xff0000) | (xna.ina.s_addr >> 16)) >> 8) | (((xna.ina.s_addr << 16) | (xna.ina.s_addr & 0xff00)) << 8);
					g_transport_title_ip_address.port = 0;
				}
				g_transport_title_address_resolved = true;
			}
			else
				g_transport_has_own_address = false;
		}
	}
	return g_transport_title_address_resolved;
}

// Finds the console's network address, the key and the key's index that belong to a secure address.
// @retail 0x7ab60
bool transport_security_resolve_address(const s_network_address_and_port *address, long local, long *index_out, XNKID *kid_out, XNKEY *key_out, XNADDR *xnaddr_out)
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
		if (local)
		{
			ina = byte_swap_long(address->ipv4_address);
			memset(xnaddr_out, 0, sizeof(*xnaddr_out));
			xnaddr_out->ina.s_addr = ina;
			result = true;
		}
		else if (transport_address_to_secure_xnet_ip(address, &ina))
		{
			IN_ADDR in_addr;

			in_addr.s_addr = ina;
			if (XNetInAddrToXnAddr(in_addr, xnaddr_out, &kid) == 0)
			{
				long i;
				s_xnet_registry_entry *entry;

				result = true;
				for (i = 0; i < 8; i++)
				{
					entry = &g_transport_key_registry[i];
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

__declspec(noinline) bool transport_security_connect(const s_network_address_and_port *address);

// Starts connecting to a secure address, and tells whether that worked.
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

// Returns the connect status of an address, or 4 when it is not a secure one.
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
		case 0:
			return 0;
		case 1:
			return 1;
		case 2:
			return 2;
		case 3:
			return 3;
		}
	}

	return 4;
}

// Fills eight bytes with random values that are not all zero.
// @retail 0x7ad50
void transport_get_random_identifier(byte *buffer)
{
	do
	{
		transport_get_random_bytes(8, buffer);
	}
	while (memcmp(g_transport_zero_identifier, buffer, 8) == 0);
}

// Reads the console's Ethernet address and keeps it.
// @retail 0x7ae70
void transport_store_hardware_address(void)
{
	XNADDR xna;

	memset(&xna, 0, sizeof(xna));
	XNetGetTitleXnAddr(&xna);
	memcpy(g_transport_hardware_address, xna.abEnet, 6);
}

// Creates the pool that holds the quality of service attempts.
// @retail 0x7b3e0
void qos_attempts_initialize(void)
{
	memset(&g_qos_attempts_available, 0, 8);
	g_qos_attempts = data_new_inlined("transport qos attempts", 0x20, 8, 0, g_memory_virtual_allocator);
}

// Releases every quality of service attempt and shuts their pool down.
// @retail 0x7b430
void qos_attempts_release_all(void)
{
	if (g_qos_attempts_available)
	{
		s_data_datum_iterator iterator;
		iterator.data = g_qos_attempts;
		iterator.index = NONE;
		s_record_pool *pool = g_qos_attempts;
		long index;

		while ((index = data_find_index(iterator.data, iterator.index + 1)) != NONE)
		{
			data_datum_iterator_set_current(&iterator, pool, index);
			qos_release(iterator.datum_index);
		}
		g_qos_attempts->valid = 0;
		g_qos_attempts_available = false;
	}
}


/* the session description as the network codecs pack it into a bit stream */
struct s_session_packet
{
	word flag0;
	byte unknown2;
	char field3;
	word name[32];
	long type;
	dword field48;
	dword field4c;
	dword field50;
	dword field54;
	dword field58;
	byte unknown5c[0x18];
	dword field74;
	dword field78;
	dword field7c;
	dword field80;
	dword field84;
	dword field88;
	byte unknown8c[0x18];
	dword fielda4;
	dword fielda8;
	dword fieldac;
	byte unknownb0[4];
	dword fieldb4;
	byte unknownb8[0x14];
	char fieldcc[12];
	byte unknownd8[0x18];
	union
	{
		dword d[6];
		short w[14];
	} u;
	byte unknown10c[0x130 - 0x10c];
};

/* a value in 0..maximum, written in the fewest bits that hold the maximum */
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

// Writes a game variant into a bit stream, with the settings of its game type.
// @retail 0x7cc50
void __stdcall game_variant_encode(s_bitstream *stream, void *part)
{
	const s_session_packet *packet = (const s_session_packet *)part;
	long i;

	stream_write_checked(stream, packet->type, 4);
	if (packet->type)
	{
		stream_write_checked(stream, packet->flag0, 1);
		i = 0;
		for (; i < 32; i++)
		{
			word c = packet->name[i];
			bitstream_write_number(stream, c, 16);
			if (c == 0)
			{
				break;
			}
		}
		stream_write_checked(stream, packet->field3 + 1, 7);
		stream_write_checked(stream, packet->field48, 15);
		STREAM_WRITE_RANGE(stream, packet->field4c, 6);
		stream_write_checked(stream, packet->field50, 16);
		stream_write_checked(stream, packet->field54, 16);
		STREAM_WRITE_RANGE(stream, packet->field58, 3);
		STREAM_WRITE_RANGE(stream, packet->field74, 0x10);
		STREAM_WRITE_RANGE(stream, packet->field78, 0x10);
		stream_write_checked(stream, packet->field7c, 16);
		stream_write_checked(stream, packet->field80, 16);
		stream_write_checked(stream, packet->field84, 16);
		STREAM_WRITE_RANGE(stream, packet->field88, 2);
		STREAM_WRITE_RANGE(stream, packet->fielda4, 2);
		STREAM_WRITE_RANGE(stream, packet->fielda8, 2);
		stream_write_checked(stream, packet->fieldac, 16);
		STREAM_WRITE_RANGE(stream, packet->fieldb4, 8);
		STREAM_WRITE_RANGE(stream, packet->fieldcc[0], 3);
		STREAM_WRITE_RANGE(stream, packet->fieldcc[1], 7);
		STREAM_WRITE_RANGE(stream, packet->fieldcc[2], 7);
		STREAM_WRITE_RANGE(stream, packet->fieldcc[3], 4);
		STREAM_WRITE_RANGE(stream, packet->fieldcc[4], 4);
		STREAM_WRITE_RANGE(stream, packet->fieldcc[5], 4);
		STREAM_WRITE_RANGE(stream, packet->fieldcc[6], 6);
		STREAM_WRITE_RANGE(stream, packet->fieldcc[7], 6);
		STREAM_WRITE_RANGE(stream, packet->fieldcc[8], 0x13);
		STREAM_WRITE_RANGE(stream, packet->fieldcc[9], 3);
		STREAM_WRITE_RANGE(stream, packet->fieldcc[10], 0x14);
		STREAM_WRITE_RANGE(stream, packet->fieldcc[11], 0x14);

		switch (packet->type)
		{
		case 9:
			stream_write_checked(stream, packet->u.w[12], 16);
			stream_write_checked(stream, packet->u.w[13], 16);
		case 1:
			stream_write_checked(stream, packet->u.d[0], 8);
			stream_write_checked(stream, packet->u.d[1], 16);
			STREAM_WRITE_RANGE(stream, packet->u.d[2], 2);
			STREAM_WRITE_RANGE(stream, packet->u.d[3], 1);
			STREAM_WRITE_RANGE(stream, packet->u.d[4], 3);
			STREAM_WRITE_RANGE(stream, packet->u.d[5], 2);
			return;
		case 2:
			stream_write_checked(stream, packet->u.d[0], 3);
			break;
		case 3:
			stream_write_checked(stream, packet->u.d[0], 3);
			STREAM_WRITE_RANGE(stream, packet->u.w[2], 3);
			STREAM_WRITE_RANGE(stream, packet->u.w[3], 1);
			STREAM_WRITE_RANGE(stream, packet->u.w[4], 2);
			STREAM_WRITE_RANGE(stream, packet->u.w[5], 3);
			break;
		case 4:
			stream_write_checked(stream, packet->u.d[0], 5);
			stream_write_checked(stream, packet->u.w[2], 16);
			return;
		case 7:
			stream_write_checked(stream, packet->u.d[0], 7);
			STREAM_WRITE_RANGE(stream, packet->u.w[2], 2);
			break;
		case 8:
			STREAM_WRITE_RANGE(stream, packet->u.w[0], 8);
			stream_write_checked(stream, packet->u.w[1], 16);
			stream_write_checked(stream, packet->u.w[2], 16);
			break;
		default:
			__assume(0);
		}
	}
}
bool player_appearance_is_valid(s_player_appearance *appearance);

// Reads a player's colors and emblem from a bit stream, and tells whether they are valid.
// @retail 0x7efa0
bool player_appearance_decode(s_bitstream *stream, s_player_appearance *appearance)
{
	memset(appearance, 0, sizeof(*appearance));
	appearance->colors[0] = (char)(bitstream_read_number(stream, 5) - 1);
	appearance->colors[1] = (char)(bitstream_read_number(stream, 5) - 1);
	appearance->colors[2] = (char)(bitstream_read_number(stream, 5) - 1);
	appearance->colors[3] = (char)(bitstream_read_number(stream, 5) - 1);
	appearance->unknown04[0] = (byte)(bitstream_read_number(stream, 3) - 1);
	appearance->unknown04[1] = (byte)bitstream_read_number(stream, 6);
	appearance->unknown04[2] = (byte)bitstream_read_number(stream, 6);
	appearance->unknown04[3] = (byte)bitstream_read_number(stream, 4);
	return player_appearance_is_valid(appearance);
}

struct s_player_message_properties
{
	word name[32];
	s_player_appearance appearance;
	word group_name[16];
	byte identity[12];
	char index;
	byte flags;
	char value7e;
	char value7f;
	bool flag80;
	char value81;
	byte unknown82[2];
	long value84;
	short value88;
	short value8a;
	long value8c;
};

// Reads a player's properties from a bit stream, and tells whether they are valid.
// @retail 0x7ca70
byte player_properties_decode(s_bitstream *stream, void *destination)
{
	s_player_message_properties *properties = (s_player_message_properties *)destination;
	read_word_string(stream, properties->name, 32);
	bool appearance_valid = player_appearance_decode(stream, &properties->appearance);
	if (bitstream_read_flag(stream))
	{
		bitstream_read_buffer(stream, properties->identity, 96);
		bitstream_read_wide_string(stream, properties->group_name, 16);
	}
	else
	{
		memset(properties->identity, 0, sizeof(properties->identity));
		memset(properties->group_name, 0, sizeof(properties->group_name));
	}
	if (bitstream_read_flag(stream))
		properties->index = (char)bitstream_read_number(stream, 4);
	else
		properties->index = NONE;
	if (bitstream_read_flag(stream))
		properties->value7e = (char)bitstream_read_number(stream, 7);
	else
		properties->value7e = NONE;
	if (bitstream_read_flag(stream))
		properties->value7f = (char)bitstream_read_number(stream, 7);
	else
		properties->value7f = NONE;
	if (bitstream_read_flag(stream))
	{
		properties->value84 = bitstream_read_number(stream, 4);
		if (bitstream_read_flag(stream))
			properties->value88 = (short)bitstream_read_number(stream, 7);
		else
			properties->value88 = NONE;
		if (bitstream_read_flag(stream))
			properties->value8a = (short)bitstream_read_number(stream, 7);
		else
			properties->value8a = NONE;
		if (bitstream_read_flag(stream))
			properties->value8c = bitstream_read_number(stream, 30);
		else
			properties->value8c = NONE;
	}
	else
	{
		properties->value84 = NONE;
		properties->value8a = NONE;
		properties->value88 = NONE;
		properties->value8c = NONE;
	}
	properties->flags = (byte)bitstream_read_number(stream, 2);
	properties->flag80 = bitstream_read_flag(stream) != 0;
	properties->value81 = (char)bitstream_read_number(stream, 3);
	if (wcslen((const wchar_t *)properties->name) < 32 && appearance_valid &&
		(properties->index == NONE || (properties->index >= 0 && properties->index < 16)) &&
		properties->value81 >= 0 && properties->value81 < 8)
		return true;
	return false;
}

struct s_session_message_values
{
	short unknown00;
	short type;
	long mode;
	long value08;
	long value0c;
	long value10;
	byte data14[8];
	byte data1c[16];
	byte data2c[36];
	long value50;
	long value54;
	long count58;
	long count5c;
	long count60;
	long count64;
	dword value68;
	dword value6c;
	long index70;
	long value74;
	long value78;
	long value7c;
	long value80;
	long value84;
	long count88;
	dword identities[16][3];
};

// Tells whether the values of a matchmaking session's description lie within their limits.
// @retail 0x7da60
bool matchmaking_session_is_valid(const s_session_message_values *values)
{
	if (values && values->type >= 0 && values->type < 2 &&
		values->mode >= 0 && values->mode < 5 &&
		(values->value08 == NONE || (values->value08 > 0 && values->value08 <= 0xfffe)) &&
		(values->value0c == NONE || (values->value0c > 0 && values->value0c <= 0xfffe)) &&
		values->count58 >= 0 && values->count58 <= 16 &&
		values->count5c >= 0 && values->count5c <= 16 &&
		values->count60 >= 0 && values->count60 <= 16 &&
		values->count64 >= 0 && values->count64 <= 16 &&
		values->value68 < 0x10000 && values->value6c < 0x10000 &&
		values->index70 >= 0 && values->index70 < 16)
		return true;
	return false;
}

// Reads a matchmaking session's description from a bit stream, and tells whether it is valid.
// @retail 0x7df00
bool matchmaking_session_decode(s_bitstream *stream, s_session_message_values *values)
{
	values->unknown00 = (short)bitstream_read_number(stream, 8);
	values->type = (short)bitstream_read_number(stream, 2);
	values->mode = bitstream_read_number(stream, 3);
	values->value08 = bitstream_read_number(stream, 16) - 1;
	values->value0c = bitstream_read_number(stream, 16) - 1;
	values->value10 = bitstream_read_number(stream, 4);
	bitstream_read_buffer(stream, values->data14, 64);
	bitstream_read_buffer(stream, values->data1c, 128);
	bitstream_read_buffer(stream, values->data2c, 288);
	bitstream_read_buffer(stream, &values->value50, 32);
	bitstream_read_buffer(stream, &values->value54, 32);
	values->count58 = bitstream_read_number(stream, 5);
	values->count5c = bitstream_read_number(stream, 5);
	values->count60 = bitstream_read_number(stream, 5);
	values->count64 = bitstream_read_number(stream, 5);
	values->value68 = bitstream_read_number(stream, 16);
	values->value6c = bitstream_read_number(stream, 16);
	values->index70 = bitstream_read_number(stream, 4);
	bitstream_read_buffer(stream, &values->value74, 32);
	values->value78 = bitstream_read_number(stream, 7);
	values->value7c = bitstream_read_number(stream, 7);
	values->value80 = bitstream_read_number(stream, 7);
	values->value84 = bitstream_read_number(stream, 7);
	values->count88 = bitstream_read_number(stream, 4);
	for (long i = 0; i < 16; i++)
	{
		if (i < values->count88)
			bitstream_read_buffer(stream, values->identities[i], 96);
		else
			memset(values->identities[i], 0, sizeof(values->identities[i]));
	}
	if (!stream_overflowed(stream) && matchmaking_session_is_valid(values))
		return true;
	return false;
}

// Reads a matchmaking session's description from the data of a quality of service reply.
// @retail 0x7e080
bool matchmaking_session_decode_buffer(const byte *data, long size, s_session_message_values *values)
{
	bool result = false;
	if (size > 0 && data)
	{
		s_bitstream stream;
		stream.unknown08 = 1;
		stream_set_buffer(&stream, data, size);
		bitstream_begin_reading(&stream);
		result = matchmaking_session_decode(&stream, values) && stream.bit_position <= (stream.size_in_bytes << 3) && !stream.error;
	}
	return result;
}

struct s_message_identity
{
	dword words[3];
};

struct s_message_player_identity
{
	s_message_identity identity;
	byte unknown0c[0x13c - 0xc];
};

struct s_message_identities
{
	byte unknown00[0x10d0];
	dword player_mask;
	byte unknown10d4[0x11ec - 0x10d4];
	s_message_player_identity players[16];
};

// Tells whether all players of a session belong to one group, and if not, whether any has none.
// @retail 0x7ed20
bool session_players_share_group(const s_message_identities *message, s_message_identity *common, bool *missing_out, bool *different_out)
{
	bool found = false;
	bool missing = false;
	bool different = false;
	s_message_identity first;
	dword mask = message->player_mask;
	for (long i = 0; i < 16; i++)
	{
		if (mask & (1 << i))
		{
			if (memcmp(&message->players[i].identity, g_network_empty_identifier, sizeof(first)) != 0)
			{
				if (found)
				{
					if (memcmp(&first, &message->players[i].identity, sizeof(first)) != 0)
						different = true;
				}
				else
				{
					first = message->players[i].identity;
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
		*common = first;
	return result;
}

// Writes a player's colors and emblem into a bit stream.
// @retail 0x7ee10
void player_appearance_encode(s_bitstream *stream, const s_player_appearance *appearance)
{
	stream_write_checked(stream, appearance->colors[0] + 1, 5);
	stream_write_checked(stream, appearance->colors[1] + 1, 5);
	stream_write_checked(stream, appearance->colors[2] + 1, 5);
	stream_write_checked(stream, appearance->colors[3] + 1, 5);
	stream_write_checked(stream, (char)appearance->unknown04[0] + 1, 3);
	stream_write_checked(stream, appearance->unknown04[1], 6);
	stream_write_checked(stream, appearance->unknown04[2], 6);
	stream_write_checked(stream, appearance->unknown04[3], 4);
}

/* the title's address: the XNet address and the transport address, read
   again while the transport runs; true when the title has one */
// @retail 0x7aaa0
bool transport_get_title_address(XNADDR *xnaddr, s_network_address_and_port *address)
{
	if (g_transport_globals.initialized && g_transport_globals.started)
		transport_title_address_update();
	if (xnaddr)
		*xnaddr = g_transport_title_xnet_address;
	if (address)
		*address = g_transport_title_ip_address;
	return g_transport_has_own_address;
}

#include "network_configuration_records.h"

struct s_member_quality_entry
{
	byte unknown00[0x90];
	long first;
	long second;
	long kind;
	dword mask;
	byte unknowna0[0x10c - 0xa0];
};
struct s_member_quality_collection
{
	byte unknown00[8];
	long count;
	s_member_quality_entry entries[16];
};

// Finds the member with the best bandwidth that reaches all others, and how many players it can host.
// @retail 0x7e100
void network_session_choose_best_host(long current, const s_member_quality_collection *collection,
	long *selected, long *first, long *second, long *level)
{
	long best = NONE;
	long best_first = 0;
	long best_second = 0;
	if (current != NONE)
	{
		best = current;
		best_first = collection->entries[current].first;
		best_second = collection->entries[current].second;
	}
	long count = collection->count;
	for (long i = 0; i < count; i++)
	{
		const s_member_quality_entry *entry = &collection->entries[i];
		if ((!g_network_configuration.flag1ac || entry->kind != 3) &&
			entry->first >= g_network_configuration.valued0 &&
			entry->second >= g_network_configuration.valuecc &&
			entry->mask == (dword)((1 << count) - 1) &&
			entry->second >= best_second + g_network_configuration.valued4)
		{
			best = i;
			best_first = entry->first;
			best_second = entry->second;
		}
	}
	long quality = 0;
	for (long j = 16; j > 0; j--)
	{
		if (best_second >= g_network_configuration.value40[j])
		{
			quality = j;
			break;
		}
	}
	if (quality <= g_network_configuration.valuec8)
		quality = g_network_configuration.valuec8;
	if (selected)
		*selected = best;
	if (first)
		*first = best_first;
	if (second)
		*second = best_second;
	if (level)
		*level = quality;
}

struct s_session_description_payload
{
	short field0;
	short field2;
	long field4;
	long field8;
	long fieldc;
	long field10;
	byte field14[8];
	byte field1c[16];
	byte field2c[36];
	long field50;
	long field54;
	long field58;
	long field5c;
	long field60;
	long field64;
	long field68;
	long field6c;
	long field70;
	long field74;
	long field78;
	long field7c;
	long field80;
	long field84;
	long count;
	byte identities[16][12];
};

// Writes a matchmaking session's description into a bit stream.
// @retail 0x7db10
void matchmaking_session_encode(s_bitstream *stream, const s_session_description_payload *message)
{
	stream_write_checked(stream, message->field0, 8);
	stream_write_checked(stream, message->field2, 2);
	stream_write_checked(stream, message->field4, 3);
	stream_write_checked(stream, message->field8 + 1, 16);
	stream_write_checked(stream, message->fieldc + 1, 16);
	stream_write_checked(stream, message->field10, 4);
	bitstream_write_buffer(stream, message->field14, 64);
	bitstream_write_buffer(stream, message->field1c, 128);
	bitstream_write_buffer(stream, message->field2c, 288);
	bitstream_write_buffer(stream, &message->field50, 32);
	bitstream_write_buffer(stream, &message->field54, 32);
	stream_write_checked(stream, message->field58, 5);
	stream_write_checked(stream, message->field5c, 5);
	stream_write_checked(stream, message->field60, 5);
	stream_write_checked(stream, message->field64, 5);
	stream_write_checked(stream, message->field68, 16);
	stream_write_checked(stream, message->field6c, 16);
	stream_write_checked(stream, message->field70, 4);
	bitstream_write_buffer(stream, &message->field74, 32);
	stream_write_checked(stream, message->field78, 7);
	stream_write_checked(stream, message->field7c, 7);
	stream_write_checked(stream, message->field80, 7);
	stream_write_checked(stream, message->field84, 7);
	stream_write_checked(stream, message->count, 4);
	for (long i = 0; i < message->count; i++)
		bitstream_write_buffer(stream, message->identities[i], 96);
}

#include "game_variant_validation.h"
bool game_variant_validate_or_reset(s_game_variant *variant);

#define SESSION_READ_RANGE(destination, type, maximum) \
	{ \
		long bits = 0; \
		do { bits++; } while (((1 << bits) - 1) < (maximum)); \
		(destination) = (type)bitstream_read_number(stream, bits); \
	}

// Reads a game variant from a bit stream, and tells whether it is valid.
// @retail 0x7d520
bool game_variant_decode(s_bitstream *stream, void *part)
{
	bool result = true;
	s_session_packet *packet = (s_session_packet *)part;
	packet->type = bitstream_read_number(stream, 4);
	if (packet->type)
	{
		packet->flag0 = (word)bitstream_read_number(stream, 1);
		bitstream_read_wide_string(stream, packet->name, 32);
		packet->field3 = (char)(bitstream_read_number(stream, 7) - 1);
		packet->field48 = (dword)bitstream_read_number(stream, 15);
		SESSION_READ_RANGE(packet->field4c, dword, 6);
		packet->field50 = (dword)bitstream_read_number(stream, 16);
		packet->field54 = (dword)bitstream_read_number(stream, 16);
		SESSION_READ_RANGE(packet->field58, dword, 3);
		SESSION_READ_RANGE(packet->field74, dword, 0x10);
		SESSION_READ_RANGE(packet->field78, dword, 0x10);
		packet->field7c = (dword)bitstream_read_number(stream, 16);
		packet->field80 = (dword)bitstream_read_number(stream, 16);
		packet->field84 = (dword)bitstream_read_number(stream, 16);
		SESSION_READ_RANGE(packet->field88, dword, 2);
		SESSION_READ_RANGE(packet->fielda4, dword, 2);
		SESSION_READ_RANGE(packet->fielda8, dword, 2);
		packet->fieldac = (dword)bitstream_read_number(stream, 16);
		SESSION_READ_RANGE(packet->fieldb4, dword, 8);
		SESSION_READ_RANGE(packet->fieldcc[0], char, 3);
		SESSION_READ_RANGE(packet->fieldcc[1], char, 7);
		SESSION_READ_RANGE(packet->fieldcc[2], char, 7);
		SESSION_READ_RANGE(packet->fieldcc[3], char, 4);
		SESSION_READ_RANGE(packet->fieldcc[4], char, 4);
		SESSION_READ_RANGE(packet->fieldcc[5], char, 4);
		SESSION_READ_RANGE(packet->fieldcc[6], char, 6);
		SESSION_READ_RANGE(packet->fieldcc[7], char, 6);
		SESSION_READ_RANGE(packet->fieldcc[8], char, 0x13);
		SESSION_READ_RANGE(packet->fieldcc[9], char, 3);
		SESSION_READ_RANGE(packet->fieldcc[10], char, 0x14);
		SESSION_READ_RANGE(packet->fieldcc[11], char, 0x14);

		switch (packet->type)
		{
		case 9:
			packet->u.w[12] = (short)bitstream_read_number(stream, 16);
			packet->u.w[13] = (short)bitstream_read_number(stream, 16);
		case 1:
			packet->u.d[0] = (dword)bitstream_read_number(stream, 8);
			packet->u.d[1] = (dword)bitstream_read_number(stream, 16);
			SESSION_READ_RANGE(packet->u.d[2], dword, 2);
			SESSION_READ_RANGE(packet->u.d[3], dword, 1);
			SESSION_READ_RANGE(packet->u.d[4], dword, 3);
			SESSION_READ_RANGE(packet->u.d[5], dword, 2);
			break;
		case 2:
			packet->u.d[0] = (dword)bitstream_read_number(stream, 3);
			break;
		case 3:
			packet->u.d[0] = (dword)bitstream_read_number(stream, 3);
			SESSION_READ_RANGE(packet->u.w[2], short, 3);
			SESSION_READ_RANGE(packet->u.w[3], short, 1);
			SESSION_READ_RANGE(packet->u.w[4], short, 2);
			SESSION_READ_RANGE(packet->u.w[5], short, 3);
			break;
		case 4:
			packet->u.d[0] = (dword)bitstream_read_number(stream, 5);
			packet->u.w[2] = (short)bitstream_read_number(stream, 16);
			break;
		case 7:
			packet->u.d[0] = (dword)bitstream_read_number(stream, 7);
			SESSION_READ_RANGE(packet->u.w[2], short, 2);
			break;
		case 8:
			SESSION_READ_RANGE(packet->u.w[0], short, 8);
			packet->u.w[1] = (short)bitstream_read_number(stream, 16);
			packet->u.w[2] = (short)bitstream_read_number(stream, 16);
			break;
		default:
			result = false;
			break;
		}
		if (result)
		{
			s_game_variant checked;
			memcpy(&checked, packet, sizeof(checked));
			result = game_variant_validate_or_reset(&checked);
		}
	}
	else
		memset(packet, 0, sizeof(s_game_variant));
	return result;
}

#undef SESSION_READ_RANGE


// Writes a player's properties into a bit stream.
// @retail 0x7c5a0
void player_properties_encode(s_bitstream *stream, const void *source)
{
	const s_player_message_properties *properties = (const s_player_message_properties *)source;
	for (long i = 0; i < 32; i++)
	{
		word character = properties->name[i];
		bitstream_write_number(stream, character, 16);
		if (!character) break;
	}
	player_appearance_encode(stream, &properties->appearance);
	bool has_identity = memcmp(properties->identity, g_network_empty_identifier, sizeof(properties->identity)) != 0;
	stream_write_bit(stream, has_identity);
	if (has_identity)
	{
		bitstream_write_buffer(stream, properties->identity, 96);
		for (long i = 0; i < 16; i++)
		{
			word character = properties->group_name[i];
			bitstream_write_number(stream, character, 16);
			if (!character) break;
		}
	}
	stream_write_bit(stream, properties->index != NONE);
	if (properties->index != NONE) stream_write_checked(stream, properties->index, 4);
	stream_write_bit(stream, properties->value7e != NONE);
	if (properties->value7e != NONE) stream_write_checked(stream, properties->value7e, 7);
	stream_write_bit(stream, properties->value7f != NONE);
	if (properties->value7f != NONE) stream_write_checked(stream, properties->value7f, 7);
	stream_write_bit(stream, properties->value84 != NONE);
	if (properties->value84 != NONE)
	{
		stream_write_checked(stream, properties->value84, 4);
		stream_write_bit(stream, properties->value88 != NONE);
		if (properties->value88 != NONE) stream_write_checked(stream, properties->value88, 7);
		stream_write_bit(stream, properties->value8a != NONE);
		if (properties->value8a != NONE) stream_write_checked(stream, properties->value8a, 7);
		stream_write_bit(stream, properties->value8c != NONE);
		if (properties->value8c != NONE) stream_write_checked(stream, properties->value8c, 30);
	}
	stream_write_checked(stream, (char)properties->flags, 2);
	stream_write_bit(stream, *(const char *)&properties->flag80 > 0);
	stream_write_checked(stream, properties->value81, 3);
}

#include "network_session_records.h"
#include "session_states.h"
#include "matchmaking_hopper.h"

long matchmaking_hopper_lowest_matched_rating(long count, s_surface_description *variant);
long matchmaking_hopper_maximum_party_size(s_surface_description *variant);
long matchmaking_hopper_get_minimum_players(s_surface_description *variant);
long matchmaking_hopper_get_player_capacity(s_surface_description *variant);
bool matchmaking_hopper_is_party_limited(s_surface_description *variant);
long matchmaking_hopper_get_maximum_imbalance(s_surface_description *variant);
long network_session_get_maximum_players(c_network_game_session *session);
bool balance_teams_by_count(long team_count, long maximum_team_size, bool flag_parties, long minimum,
	long maximum, bool use_parties, long player_count, const long *parties, long *imbalance);
bool balance_teams_can_add(long extra_count, long team_count, long maximum_team_size, bool flag_parties,
	long minimum, long maximum, bool use_parties, long maximum_imbalance, long player_count, const long *parties);

struct s_session_summary;
long session_summary_get_machine_highest_value(s_session_summary *summary, long machine_index);
long matchmaking_hopper_get_team_count(s_surface_description *variant);
long matchmaking_hopper_minimum_party_team(s_surface_description *variant);
long matchmaking_hopper_maximum_party_team(s_surface_description *variant);
bool matchmaking_hopper_has_teams(s_surface_description *variant);
bool matchmaking_hopper_has_party_teams(s_surface_description *variant);

struct s_ratings_summary
{
	long machine_count;
	s_session_id machine_ids[16];
	s_message_identity machine_users[16];
	long machine_times[16];
	long player_count;
	s_message_identity players[16];
	long first[16], second[16], groups[16];
};
struct s_matchmaking_ratings
{
	long average, maximum, minimum, player_count, rated_count;
	s_message_identity identities[16];
	long first[16], second[16], adjusted[16], groups[16];
	long group_count;
	long rated_counts[16], total_counts[16], averages[16];
	s_message_identity group_identities[16];
	long imbalance;
	dword add_mask, group_mask;
};

static inline long ratings_party_spread(s_surface_description *variant)
{
	long result = 0;
	if (variant->type == 5)
	{
		result = variant->teams.maximum_imbalance;
	}
	else if (variant->type == 4 && variant->teams.party_team_limits)
	{
		result = variant->teams.party_team_spread;
	}
	return result;
}

/* the text of 0x63220: retail expands it here only (0x6e910 calls it), with the hopper lookup expanded too, while
   0x63220 itself calls 0x192e60 */
static inline long summary_get_player_value(s_session_summary *summary, long player_index, long variant_index)
{
	const s_ratings_summary *ratings = (const s_ratings_summary *)summary;
	long value = ratings->first[player_index];
	long result = value;
	if (value != NONE)
	{
		s_surface_description *variant = matchmaking_hopper_at(variant_index);
		if (variant_index)
		{
			long highest = session_summary_get_machine_highest_value(summary, ratings->groups[player_index]);
			if (highest != NONE)
				result = value > matchmaking_hopper_lowest_matched_rating(highest, variant) ? value : matchmaking_hopper_lowest_matched_rating(highest, variant);
		}
	}
	return result;
}

// Matches retail. The nested `if (result)` blocks, the else-chain over the hopper's limits and the `while` loop over
// the parties are here for tools/build.py's inline limit of 71; at retail's 64 a `for` loop and one condition for each
// group of tests match too (docs/INLINE_LIMIT.md).
// @retail 0x7e210
bool matchmaking_session_rate_players(c_network_game_session *session, s_matchmaking_ratings *out)
{
	long variant_index = session->get_value_49c8();
	s_surface_description *variant = matchmaking_hopper_get(variant_index);
	const s_ratings_summary *summary = (const s_ratings_summary *)session_get_data_4a00(session);
	long capacity = network_session_get_maximum_players(session);
	bool result = true;
	memset(out, 0, sizeof(*out));
	long player_count = summary ? summary->player_count : 0;
	if (!summary || player_count > capacity)
		result = false;
	if (result)
	{
		if (!variant)
			result = false;
		else if (capacity > matchmaking_hopper_get_player_capacity(variant))
			result = false;
		else if (capacity < matchmaking_hopper_get_minimum_players(variant))
			result = false;
	}
	if (result)
	{
		if (variant->type == 5)
		{
			for (long i = 0; i < summary->machine_count; i++)
			{
				if (memcmp(&summary->machine_users[i], g_network_empty_identifier, sizeof(summary->machine_users[i])) == 0)
					result = false;
			}
		}
		if (result)
		{
			long available = capacity - player_count;
			bool complete = false;
			out->average = out->minimum = out->maximum = NONE;
			out->player_count = summary->player_count;
			out->rated_count = 0;
			out->maximum = 0;
			out->minimum = 127;
			out->average = 0;
			for (long i = 0; i < out->player_count; i++)
			{
				long value = summary->first[i];
				out->identities[i] = summary->players[i];
				out->groups[i] = summary->groups[i];
				out->first[i] = value;
				out->second[i] = summary->second[i];
				out->adjusted[i] = summary_get_player_value((s_session_summary *)summary, i, variant_index);
				if (!(out->identities[i].words[2] & 3))
				{
					out->maximum = out->maximum > value ? out->maximum : value;
					out->minimum = out->minimum > value ? value : out->minimum;
					out->average += value;
					out->rated_count++;
				}
			}
			if (out->rated_count == 0)
				out->average = out->minimum = out->maximum = NONE;
			else
				out->average /= out->rated_count;
			s_session_id machine_ids[16];
			out->group_count = summary->machine_count;
			for (long j = 0; j < out->group_count; j++)
			{
				machine_ids[j] = summary->machine_ids[j];
				out->averages[j] = out->rated_counts[j] = out->total_counts[j] = 0;
				out->group_identities[j] = summary->machine_users[j];
				for (long k = 0; k < out->player_count; k++)
				{
					if (out->groups[k] == j)
					{
						long value = out->first[k];
						if (!(out->identities[k].words[2] & 3))
						{
							out->averages[j] += value;
							out->rated_counts[j]++;
						}
						out->total_counts[j]++;
					}
				}
				// retail tests the array's address here (0x7e5ff-0x7e607: lea, test), so the division below always runs
				if (!out->rated_counts)
					out->averages[j] = NONE;
				else
					out->averages[j] /= out->rated_counts[j];
			}
			long party_counts[16];
			long party = 0;
			memset(party_counts, 0, sizeof(party_counts));
			while (party < out->group_count)
			{
				party_counts[out->total_counts[party] - 1]++;
				party++;
			}
			long largest = NONE;
			long smallest = NONE;
			long spread = 0;
			long valid_count = 0;
			long team_counts[16];
			memset(team_counts, 0, sizeof(team_counts));
			if (matchmaking_hopper_has_party_teams(variant))
			{
				for (long k = 0; k < out->group_count; k++)
				{
					long size = out->total_counts[k];
					if (size >= matchmaking_hopper_minimum_party_team(variant) && size <= matchmaking_hopper_maximum_party_team(variant))
					{
						team_counts[size - 1]++;
						valid_count++;
						if (smallest == NONE)
							smallest = size;
						largest = size;
						spread = largest - smallest;
					}
				}
				if (spread > ratings_party_spread(variant))
					result = false;
				if (valid_count > matchmaking_hopper_get_team_count(variant))
					result = false;
			}
			out->add_mask = out->group_mask = 0;
			if (matchmaking_hopper_has_party_teams(variant) && valid_count > 0 && valid_count < matchmaking_hopper_get_team_count(variant))
			{
				complete = true;
				for (long size = matchmaking_hopper_minimum_party_team(variant); size <= matchmaking_hopper_maximum_party_team(variant); size++)
				{
					if (largest - size <= ratings_party_spread(variant) && size - smallest <= ratings_party_spread(variant))
						out->group_mask |= 1 << (size - 1);
				}
				out->add_mask = out->group_mask;
			}
			long team_count = NONE;
			long team_size = NONE;
			if (matchmaking_hopper_has_teams(variant))
			{
				team_count = matchmaking_hopper_get_team_count(variant);
				team_size = capacity / team_count;
			}
			if (matchmaking_hopper_has_teams(variant))
			{
				bool use_parties = matchmaking_hopper_is_party_limited(variant);
				if (!balance_teams_by_count(team_count, team_size, matchmaking_hopper_has_party_teams(variant), matchmaking_hopper_minimum_party_team(variant),
					matchmaking_hopper_maximum_party_team(variant), use_parties, out->player_count, out->groups, &out->imbalance))
					result = false;
			}
			else
				out->imbalance = 0;
			if (!complete)
			{
				long excess = out->imbalance <= matchmaking_hopper_get_maximum_imbalance(variant) ? 0 : out->imbalance - matchmaking_hopper_get_maximum_imbalance(variant);
				if (excess > available)
					result = false;
			}
			if (result && !complete && variant->type != 5)
			{
				if (matchmaking_hopper_is_party_limited(variant))
				{
					if (matchmaking_hopper_has_teams(variant))
					{
						long minimum = variant->type > 3 ? (variant->type != 4 ? variant->teams.minimum_size : variant->teams.minimum_party_size) : 1;
						long maximum = matchmaking_hopper_maximum_party_size(variant);
						if (matchmaking_hopper_has_party_teams(variant))
							maximum = matchmaking_hopper_minimum_party_team(variant) - 1;
						for (long size = minimum; size <= maximum; size++)
						{
							if (size <= available && balance_teams_can_add(size, team_count, team_size, matchmaking_hopper_has_party_teams(variant),
								matchmaking_hopper_minimum_party_team(variant), matchmaking_hopper_maximum_party_team(variant), true, matchmaking_hopper_get_maximum_imbalance(variant), out->player_count, out->groups))
								out->add_mask |= 1 << (size - 1);
						}
					}
					else if (available > 0)
						out->add_mask = 1;
				}
				else
					out->add_mask = (1 << available) - 1;
			}
		}
	}
	return result;
}
