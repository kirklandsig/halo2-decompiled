#include "unknown_4cf790.h"
// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_07A9A0.CPP: the transport layer's local address cache, address
   resolution against the XNet key registry, and the QoS handle pool */

#include "unknown_11c920.h"
#include "data_array.h"
#include "data_iterator.h"
#include "globals.h"
#include "bitstream.h"
#include "unknown_07aec0.h"
#include "unknown_1946f0.h"
#include "unknown_07f720.h"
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







/* 0x46725c: points at the eight zero bytes of g_440070 (globals.h) */
const byte *g_46725c = g_440070;

void qos_release(long handle);
void transport_get_random_bytes(long count, byte *buffer);

/* 0x468758: the allocator the QoS pool and the online tasks
   (online_tasks.cpp) are built through. Retail's .data holds 0x479860. */
extern const void *g_479860;
c_data_allocator *g_468758 = (c_data_allocator *)&g_479860;

static __inline dword byte_swap_long(dword v)
{
	return (((v & 0xff0000) | (v >> 16)) >> 8) | (((v << 16) | (v & 0xff00)) << 8);
}

// @retail 0x7a9b0
bool function_07a9b0(void)
{
	if (!g_4cf791)
	{
		XNADDR xna;
		dword flags;

		memset(&g_4cf793, 0, sizeof(g_4cf793));
		memset(&g_4cf7b8, 0, sizeof(g_4cf7b8));

		flags = XNetGetTitleXnAddr(&xna);
		if (flags != XNET_GET_XNADDR_PENDING)
		{
			if (flags != XNET_GET_XNADDR_NONE)
			{
				g_4cf792 = true;
				g_4cf793 = xna;
				if (flags & (XNET_GET_XNADDR_STATIC | XNET_GET_XNADDR_DHCP | XNET_GET_XNADDR_PPPOE))
				{
					g_4cf7b8.address_length = k_ipv4_address_length;
					g_4cf7b8.ipv4_address = (((xna.ina.s_addr & 0xff0000) | (xna.ina.s_addr >> 16)) >> 8) | (((xna.ina.s_addr << 16) | (xna.ina.s_addr & 0xff00)) << 8);
					g_4cf7b8.port = 0;
				}
				g_4cf791 = true;
			}
			else
				g_4cf792 = false;
		}
	}
	return g_4cf791;
}

// @retail 0x7ab60
bool function_07ab60(const s_type_99af70 *address, long local, long *index_out, XNKID *kid_out, XNKEY *key_out, XNADDR *xnaddr_out)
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
		else if (function_07aec0(address, &ina))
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
					entry = &g_4cf7d4[i];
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

__declspec(noinline) bool function_07acc0(const s_type_99af70 *address);

// @retail 0x7acc0
bool function_07acc0(const s_type_99af70 *address)
{
	bool result = false;
	dword ina;

	if (function_07aec0(address, &ina))
	{
		IN_ADDR in_addr;

		in_addr.s_addr = ina;
		if (XNetConnect(in_addr) == 0)
			result = true;
	}

	return result;
}

// @retail 0x7acf0
long function_07acf0(const s_type_99af70 *address)
{
	dword ina;

	if (function_07aec0(address, &ina))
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

// @retail 0x7ad50
void function_07ad50(byte *buffer)
{
	do
	{
		transport_get_random_bytes(8, buffer);
	}
	while (memcmp(g_46725c, buffer, 8) == 0);
}

// @retail 0x7ae70
void function_07ae70(void)
{
	XNADDR xna;

	memset(&xna, 0, sizeof(xna));
	XNetGetTitleXnAddr(&xna);
	memcpy(g_4cf7cc, xna.abEnet, 6);
}

// @retail 0x7b3e0
void function_07b3e0(void)
{
	memset(&g_4cf8d4, 0, 8);
	g_4cf8d8 = data_new_inlined("transport qos attempts", 0x20, 8, 0, g_468758);
}

// @retail 0x7b430
void function_07b430(void)
{
	if (g_4cf8d4)
	{
		s_data_datum_iterator iterator;
		iterator.data = g_4cf8d8;
		iterator.index = NONE;
		s_record_pool *pool = g_4cf8d8;
		long index;

		while ((index = data_find_index(iterator.data, iterator.index + 1)) != NONE)
		{
			data_datum_iterator_set_current(&iterator, pool, index);
			qos_release(iterator.datum_index);
		}
		g_4cf8d8->valid = 0;
		g_4cf8d4 = false;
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
		function_1947e0((stream), (value), bits); \
	}

// @retail 0x7cc50
void __stdcall function_07cc50(s_bitstream *stream, void *part)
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
			function_195720(stream, c, 16);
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
bool function_153750(s_player_appearance *appearance);

// @retail 0x7efa0
bool function_7efa0(s_bitstream *stream, s_player_appearance *appearance)
{
	memset(appearance, 0, sizeof(*appearance));
	appearance->colors[0] = (char)(function_1959c0(stream, 5) - 1);
	appearance->colors[1] = (char)(function_1959c0(stream, 5) - 1);
	appearance->colors[2] = (char)(function_1959c0(stream, 5) - 1);
	appearance->colors[3] = (char)(function_1959c0(stream, 5) - 1);
	appearance->unknown04[0] = (byte)(function_1959c0(stream, 3) - 1);
	appearance->unknown04[1] = (byte)function_1959c0(stream, 6);
	appearance->unknown04[2] = (byte)function_1959c0(stream, 6);
	appearance->unknown04[3] = (byte)function_1959c0(stream, 4);
	return function_153750(appearance);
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

// @retail 0x7ca70
byte function_07ca70(s_bitstream *stream, void *destination)
{
	s_player_message_properties *properties = (s_player_message_properties *)destination;
	read_word_string(stream, properties->name, 32);
	bool appearance_valid = function_7efa0(stream, &properties->appearance);
	if (function_1957d0(stream))
	{
		function_195820(stream, properties->identity, 96);
		function_194fa0(stream, properties->group_name, 16);
	}
	else
	{
		memset(properties->identity, 0, sizeof(properties->identity));
		memset(properties->group_name, 0, sizeof(properties->group_name));
	}
	if (function_1957d0(stream))
		properties->index = (char)function_1959c0(stream, 4);
	else
		properties->index = NONE;
	if (function_1957d0(stream))
		properties->value7e = (char)function_1959c0(stream, 7);
	else
		properties->value7e = NONE;
	if (function_1957d0(stream))
		properties->value7f = (char)function_1959c0(stream, 7);
	else
		properties->value7f = NONE;
	if (function_1957d0(stream))
	{
		properties->value84 = function_1959c0(stream, 4);
		if (function_1957d0(stream))
			properties->value88 = (short)function_1959c0(stream, 7);
		else
			properties->value88 = NONE;
		if (function_1957d0(stream))
			properties->value8a = (short)function_1959c0(stream, 7);
		else
			properties->value8a = NONE;
		if (function_1957d0(stream))
			properties->value8c = function_1959c0(stream, 30);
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
	properties->flags = (byte)function_1959c0(stream, 2);
	properties->flag80 = function_1957d0(stream) != 0;
	properties->value81 = (char)function_1959c0(stream, 3);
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

// @retail 0x7da60
bool function_7da60(const s_session_message_values *values)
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

// @retail 0x7df00
bool function_7df00(s_bitstream *stream, s_session_message_values *values)
{
	values->unknown00 = (short)function_1959c0(stream, 8);
	values->type = (short)function_1959c0(stream, 2);
	values->mode = function_1959c0(stream, 3);
	values->value08 = function_1959c0(stream, 16) - 1;
	values->value0c = function_1959c0(stream, 16) - 1;
	values->value10 = function_1959c0(stream, 4);
	function_195820(stream, values->data14, 64);
	function_195820(stream, values->data1c, 128);
	function_195820(stream, values->data2c, 288);
	function_195820(stream, &values->value50, 32);
	function_195820(stream, &values->value54, 32);
	values->count58 = function_1959c0(stream, 5);
	values->count5c = function_1959c0(stream, 5);
	values->count60 = function_1959c0(stream, 5);
	values->count64 = function_1959c0(stream, 5);
	values->value68 = function_1959c0(stream, 16);
	values->value6c = function_1959c0(stream, 16);
	values->index70 = function_1959c0(stream, 4);
	function_195820(stream, &values->value74, 32);
	values->value78 = function_1959c0(stream, 7);
	values->value7c = function_1959c0(stream, 7);
	values->value80 = function_1959c0(stream, 7);
	values->value84 = function_1959c0(stream, 7);
	values->count88 = function_1959c0(stream, 4);
	for (long i = 0; i < 16; i++)
	{
		if (i < values->count88)
			function_195820(stream, values->identities[i], 96);
		else
			memset(values->identities[i], 0, sizeof(values->identities[i]));
	}
	if (!stream_overflowed(stream) && function_7da60(values))
		return true;
	return false;
}

// @retail 0x7e080
bool function_7e080(const byte *data, long size, s_session_message_values *values)
{
	bool result = false;
	if (size > 0 && data)
	{
		s_bitstream stream;
		stream.unknown08 = 1;
		stream_set_buffer(&stream, data, size);
		function_1947a0(&stream);
		result = function_7df00(&stream, values) && stream.bit_position <= (stream.size_in_bytes << 3) && !stream.error;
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

// @retail 0x7ed20
bool function_7ed20(const s_message_identities *message, s_message_identity *common, bool *missing_out, bool *different_out)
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
			if (memcmp(&message->players[i].identity, g_440070, sizeof(first)) != 0)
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

// @retail 0x7ee10
void function_7ee10(s_bitstream *stream, const s_player_appearance *appearance)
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
bool function_07aaa0(XNADDR *xnaddr, s_type_99af70 *address)
{
	if (g_transport_globals.initialized && g_transport_globals.started)
		function_07a9b0();
	if (xnaddr)
		*xnaddr = g_4cf793;
	if (address)
		*address = g_4cf7b8;
	return g_4cf792;
}

#include "unknown_0662e0.h"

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

// @retail 0x7e100
void function_7e100(long current, const s_member_quality_collection *collection,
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

// @retail 0x7db10
void function_7db10(s_bitstream *stream, const s_session_description_payload *message)
{
	stream_write_checked(stream, message->field0, 8);
	stream_write_checked(stream, message->field2, 2);
	stream_write_checked(stream, message->field4, 3);
	stream_write_checked(stream, message->field8 + 1, 16);
	stream_write_checked(stream, message->fieldc + 1, 16);
	stream_write_checked(stream, message->field10, 4);
	function_1955d0(stream, message->field14, 64);
	function_1955d0(stream, message->field1c, 128);
	function_1955d0(stream, message->field2c, 288);
	function_1955d0(stream, &message->field50, 32);
	function_1955d0(stream, &message->field54, 32);
	stream_write_checked(stream, message->field58, 5);
	stream_write_checked(stream, message->field5c, 5);
	stream_write_checked(stream, message->field60, 5);
	stream_write_checked(stream, message->field64, 5);
	stream_write_checked(stream, message->field68, 16);
	stream_write_checked(stream, message->field6c, 16);
	stream_write_checked(stream, message->field70, 4);
	function_1955d0(stream, &message->field74, 32);
	stream_write_checked(stream, message->field78, 7);
	stream_write_checked(stream, message->field7c, 7);
	stream_write_checked(stream, message->field80, 7);
	stream_write_checked(stream, message->field84, 7);
	stream_write_checked(stream, message->count, 4);
	for (long i = 0; i < message->count; i++)
		function_1955d0(stream, message->identities[i], 96);
}

#include "unknown_19d220.h"
bool function_19d650(s_game_variant *variant);

#define SESSION_READ_RANGE(destination, type, maximum) \
	{ \
		long bits = 0; \
		do { bits++; } while (((1 << bits) - 1) < (maximum)); \
		(destination) = (type)function_1959c0(stream, bits); \
	}

// @retail 0x7d520
bool function_07d520(s_bitstream *stream, void *part)
{
	bool result = true;
	s_session_packet *packet = (s_session_packet *)part;
	packet->type = function_1959c0(stream, 4);
	if (packet->type)
	{
		packet->flag0 = (word)function_1959c0(stream, 1);
		function_194fa0(stream, packet->name, 32);
		packet->field3 = (char)(function_1959c0(stream, 7) - 1);
		packet->field48 = (dword)function_1959c0(stream, 15);
		SESSION_READ_RANGE(packet->field4c, dword, 6);
		packet->field50 = (dword)function_1959c0(stream, 16);
		packet->field54 = (dword)function_1959c0(stream, 16);
		SESSION_READ_RANGE(packet->field58, dword, 3);
		SESSION_READ_RANGE(packet->field74, dword, 0x10);
		SESSION_READ_RANGE(packet->field78, dword, 0x10);
		packet->field7c = (dword)function_1959c0(stream, 16);
		packet->field80 = (dword)function_1959c0(stream, 16);
		packet->field84 = (dword)function_1959c0(stream, 16);
		SESSION_READ_RANGE(packet->field88, dword, 2);
		SESSION_READ_RANGE(packet->fielda4, dword, 2);
		SESSION_READ_RANGE(packet->fielda8, dword, 2);
		packet->fieldac = (dword)function_1959c0(stream, 16);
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
			packet->u.w[12] = (short)function_1959c0(stream, 16);
			packet->u.w[13] = (short)function_1959c0(stream, 16);
		case 1:
			packet->u.d[0] = (dword)function_1959c0(stream, 8);
			packet->u.d[1] = (dword)function_1959c0(stream, 16);
			SESSION_READ_RANGE(packet->u.d[2], dword, 2);
			SESSION_READ_RANGE(packet->u.d[3], dword, 1);
			SESSION_READ_RANGE(packet->u.d[4], dword, 3);
			SESSION_READ_RANGE(packet->u.d[5], dword, 2);
			break;
		case 2:
			packet->u.d[0] = (dword)function_1959c0(stream, 3);
			break;
		case 3:
			packet->u.d[0] = (dword)function_1959c0(stream, 3);
			SESSION_READ_RANGE(packet->u.w[2], short, 3);
			SESSION_READ_RANGE(packet->u.w[3], short, 1);
			SESSION_READ_RANGE(packet->u.w[4], short, 2);
			SESSION_READ_RANGE(packet->u.w[5], short, 3);
			break;
		case 4:
			packet->u.d[0] = (dword)function_1959c0(stream, 5);
			packet->u.w[2] = (short)function_1959c0(stream, 16);
			break;
		case 7:
			packet->u.d[0] = (dword)function_1959c0(stream, 7);
			SESSION_READ_RANGE(packet->u.w[2], short, 2);
			break;
		case 8:
			SESSION_READ_RANGE(packet->u.w[0], short, 8);
			packet->u.w[1] = (short)function_1959c0(stream, 16);
			packet->u.w[2] = (short)function_1959c0(stream, 16);
			break;
		default:
			result = false;
			break;
		}
		if (result)
		{
			s_game_variant checked;
			memcpy(&checked, packet, sizeof(checked));
			result = function_19d650(&checked);
		}
	}
	else
		memset(packet, 0, sizeof(s_game_variant));
	return result;
}

#undef SESSION_READ_RANGE


// @retail 0x7c5a0
void function_07c5a0(s_bitstream *stream, const void *source)
{
	const s_player_message_properties *properties = (const s_player_message_properties *)source;
	for (long i = 0; i < 32; i++)
	{
		word character = properties->name[i];
		function_195720(stream, character, 16);
		if (!character) break;
	}
	function_7ee10(stream, &properties->appearance);
	bool has_identity = memcmp(properties->identity, g_440070, sizeof(properties->identity)) != 0;
	stream_write_bit(stream, has_identity);
	if (has_identity)
	{
		function_1955d0(stream, properties->identity, 96);
		for (long i = 0; i < 16; i++)
		{
			word character = properties->group_name[i];
			function_195720(stream, character, 16);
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

#include "unknown_059ad0.h"

struct s_surface_description
{
	long type;
	long field_4;
	dword field_8;
	char names[9][0x10];
	char descriptions[9][0x80];
	char field_51c[128];
	byte unknown59c[8];
	long points[16];
	long field_5e4;
	bool flag_5e8;
	byte unknown5e9[3];
	long width, height, depth, field_5f8, field_5fc, field_600;
	bool flag_604;
	byte unknown605[3];
	long field_608, field_60c;
	byte unknown610[4];
};
struct s_game_variant_globals
{
	dword unknown0, flags;
	word count, state;
	long unknown0c, unknown10, values[3], pending_index; /* 0x2c-byte prefix (src/unknown_1932c0.cpp) */
	void *data;
	long size;
	long capacity;
};
extern s_game_variant_globals g_47d8f4;
extern s_surface_description g_551ae8[16];
s_surface_description *function_192e60(long index);
bool function_1934f0(s_surface_description *variant);
long function_1931a0(long count, s_surface_description *variant);
long function_193250(s_surface_description *variant);
long function_1932c0(s_surface_description *variant);
long function_193300(s_surface_description *variant);
bool function_193470(s_surface_description *variant);
long function_193400(s_surface_description *variant);
long network_session_get_maximum_players(c_class_58d20 *session);
bool balance_teams_by_count(long player_count, const long *parties, long team_count, long maximum_team_size,
	bool flag_parties, long minimum, long maximum, bool use_parties, long *imbalance);
bool balance_teams_can_add(long extra_count, long team_count, long maximum_team_size, bool flag_parties,
	long minimum, long maximum, bool use_parties, long maximum_imbalance, long player_count, const long *parties);

struct s_session_summary;
long session_summary_get_machine_highest_value(s_session_summary *summary, long machine_index);
long function_193440(s_surface_description *variant);
long function_1933d0(s_surface_description *variant);
long function_1933a0(s_surface_description *variant);
bool function_1934b0(s_surface_description *variant);
bool function_1934d0(s_surface_description *variant);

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
	if (variant->type == 5) return variant->field_5f8;
	if (variant->type == 4 && variant->flag_604) return *(long *)variant->unknown610;
	return 0;
}
// score 791 (was 830): The frame is 0xd0 versus 0xb4, 2808/2828 B, ret 4. Kept in M3 lane GA r157 (plain-confirmed
// across all 22 same-file functions, all 18 peers and 4 watch functions, 0 lost, masked code diffs 928 -> 732):
// replaced the four file-local duplicate helpers and raw team-type tests with the five existing matched functions
// (0x193440, 0x1933d0, 0x1933a0, 0x1934b0, 0x1934d0) including `if (function_1934d0(variant)) maximum =
// function_1933d0(variant) - 1;`, restored retail's `if (!balance_teams_by_count(...)) result = false;` (0x7ea2f),
// and replaced both countdown-pointer histogram loops with plain indexed `for` loops. Still differs: the opening
// 0x192e60 expands at entry while 0x193300 and 0x631f0 stay out of line. Earlier 855 (was 832; 841 earlier): The frame is 0xd0 versus 0xb4, 2796/2828 B (2812 B and 832 until lane 13 r223
// put the 0x91f00 call's arguments in that function's matching order). The opening variant lookup expands and the
// upper-capacity selector remains a call; imbalance now uses existing matched function_193400 with retail's false-first
// excess ternary (0x7ea40..0x7ea92) and add_mask minimum matches 0x7eaea..0x7eb08. Earlier score 841, 871, 964.
// Frame 0xd0 versus 0xb4. The opening lookup expands and the upper-capacity selector remains a call.
// Earlier score 871 (was 871; earlier 964): The frame is 0xd0 versus 0xb4. The opening variant lookup expands and the upper-capacity
// The 0xd0 frame exceeds retail by 0x1c, and the opening variant lookup expands.
// Previously noted: Earlier 964. The frame is 0xd0 versus 0xb4. The opening variant lookup expands and the upper-capacity
// selector remains a call (two stacked first lines merged in r108).
// Earlier score 871 (was 871): The frame is 0xd0 versus 0xb4. The opening variant lookup expands and the upper-capacity
// The frame remains 0xd0 versus 0xb4, the opening variant lookup expands and the capacity selector stays a call.
// the frame is 0xd0 versus 0xb4, the opening variant lookup expands,
// and the upper-capacity selector stays a call. An earlier body scored 964.
// Earlier score 871 (was 964): The frame is 0xd0 versus 0xb4. The opening variant lookup expands and the upper-capacity
// selector remains a call.
// M3 lane 14 r114 (fast with 0x73530, which matches throughout; control 871): the convention already agrees (session in
// EAX, `ret 4` in both). Retail calls 0x192e60 at the top, 0x1932c0, 0x1931a0 and 0x193250, and expands 0x193300, the
// player loop's variant lookup and 0x631f0; ours expands the top lookup and calls 0x193300 and 0x631f0. Tried: the loop's
// written-out lookup as a call to 0x192e60 1007 (2620 B: the loop's call stays out of line, the top stays expanded); the
// two early exits as `result = false; goto done;` with one return at the end 903 (2748 B); both together 1016; the first
// exit as `{ result = false; return result; }` 871 (same code); `bool result = true;` declared first 871 (same code).
// Diagnostics (one-object link screen, restored): the top call under one test becomes a call; /d2inlT40-130 on this
// file alone changes no decision; with the first exit not returning (a behaviour change) the loop's lookup, 0x631f0,
// 0x1931a0 and 0x193250 all expand, so the exit's frequency halving is what keeps the loop cold here.
// MiniMax I (11-17): no new form, no lower score (964): re-measured the baseline; retail's session arrives in EAX
// with a 0xb4 frame against our 0xd4, and that ingress is fixed by the callers in the other files, and the opening
// 0x192e60 and the capacity test are inlined or called the other way round here (both callees in other files), so
// the body stands.
// MiniMax E (11-16): no new form, no lower score (964): retail's session arrives in eax with a 0xb4 frame against our 0xd4, and that convention is fixed by the caller in a file this lane may not edit.
// MiniMax C (11-16): no new form, no lower score (766): retail takes the session in EAX and the output pointer on the
// stack (frame 0xb4), where ours takes the session from the stack (frame 0xd4), and retail calls the matched 0x192e60
// out of line where this build expands the lookup inline; the session's EAX home belongs to the callers in the other
// files.
// Earlier: 0xd4 frame versus retail's 0xb4. The opening lookup expands here and the capacity check remains a call.
// Earlier score 871 (was 964): 0xd0 frame versus retail's 0xb4. The opening lookup expands here and the capacity check remains a call.
// Earlier at 871 (was 964): 0xd0 frame versus retail's 0xb4. The opening lookup expands here and the capacity check remains a call.
// Frame 0xd0 versus retail 0xb4, with an expanded opening variant lookup
// and a capacity selector call. The dword histogram trials reduce the frame to 0xb0.
// Independent dword histograms reduce the frame to 0xb0.
// Earlier score 942 (was 964): 0xd4 frame versus retail's 0xb4. The opening lookup expands here and the capacity check remains a call.
// Earlier: frame 0xd4 against retail's 0xb4; the session now arrives in EAX as retail, but the top 0x192e60 is
// frame 0xd0 against retail's 0xb4; the session now arrives in EAX as retail, but the top 0x192e60 is
// inlined and the capacity test and 0x631f0 are calls (retail the reverse). Earlier first line 766 (was 766): the session on the stack
// coordinator 11-16: the player loop's group-highest scan through the existing 0x631f0 (retail inlines
// it here; network_session_membership.cpp calls it the same way), kept because it matches 0x73530 (the session reaches it
// in EAX); 2684 bytes against retail's 2828, the top 0x192e60 still inlined and 0x631f0 still a call (retail the reverse).
// Earlier 766 (was 766): the frame is 0xd4 where retail's is 0xb4, the session comes in on the stack
// where retail passes it in EAX and the output pointer on the stack, and the opening lookup is
// expanded here while retail calls the matched 0x192e60 out of line.
// MiniMax H (11-12): no new form, no lower score (766): the frame is still 0xd4 against retail's 0xb4, the session still comes in on the stack where retail passes it in eax with the output pointer on the stack, and the opening lookup is still expanded here while retail calls the matched 0x192e60 out of line.
// MiniMax S (11-11): no new form, no lower score (766): the frame is 0xd4 against retail's 0xb4, the session
// comes in on the stack where retail passes it in EAX with the output pointer on the stack, and the opening
// lookup is expanded here while retail calls the matched 0x192e60 out of line; the session's EAX home belongs
// to the callers in other files.
// MiniMax E (11-05): no new form, no lower score; the session's EAX home belongs to the caller's
// declaration, which this lane may not change.
// w14C (11-06): walked against retail block by block; no behaviour difference. The histogram cells are dwords in retail
// (0x10 dwords cleared at 0x7e66c/0x7e6a5 with rep stosd, 4-byte inc at 0x7e682-0x7e68f and 0x7e740-0x7e74d); `long
// histogram[16]` with a memset for each clear recovers retail's frame 0xb4 (machine_ids and the histogram share slots)
// but scores 844 (2772 bytes). The histogram is never read, so it is not kept without a match. Tried: the add-loop minimum as a
// three-way type 5/4/other (no effect).
// Earlier note (766, was 766; round 103 unchanged): the frame is 0xd4 where retail's is 0xb4, the session comes in on the stack
// Earlier 766 (was 766; round 103 unchanged): the frame is 0xd4 where retail's is 0xb4, the session comes in on the stack
// where retail passes it in EAX and the output pointer on the stack, and the opening lookup is
// expanded here while retail calls the matched 0x192e60 out of line.
// Earlier: Frame 0xd4/0xb4, stacked session and protected opening lookup expansion remain.
// Earlier: retail's frame is 0xb4 and it takes the session in EAX and the output pointer
// on the stack, while ours has a 0xd4 frame and takes both on the stack; retail also calls the matched
// 0x192e60 out of line, ours inlines it.
// frame 0xd4 versus 0xb4, opening session home and lookup expansion remain; tried byte
// Frame 0xd4 versus 0xb4, session input and initial lookup expansion remain.
// Earlier: frame 0xd4 versus 0xb4, opening session home and lookup expansion remain; tried byte
// private histogram 852; wide group decision 840; shared group total base 879; native group identity copy
// 918; membership native maximum 834.
// frame 0xd4 versus 0xb4; session entry and lookup differ.
// Reduced preview 864 (754 code); ID phase 864; phased dword histogram 885;
// histogram phase 934; bound snapshots 936; split guards 864; capacity inline 920.
// frame/session/lookup still differ; reduced preview 864.
// Early team scalars 896; early party scalars 922; group observation 865;
// member-rating observation 864; allowed-imbalance observation 956; all restored.
// word histogram initialized at declaration; frame 0xd4 versus 0xb4 remains.
// Fast long result 873; byte result 868; later group decision 884; word initialization 848;
// final spread 873. Code-plus-extent 804/798/806/777/792 versus preview 788.
// Frame 0xd4 versus 0xb4 and session/lookup homes remain; scalar machine ID copy 840; player identity memmove 855; chained initial extrema 777; shared limited predicate 928; shared team-mode predicate 786 (fast).
// Frame 0xd4 versus 0xb4 and session/lookup homes remain. Shared player rating 831;
// descending rating scan 850; group scalar accumulators 868; group mask accumulator 804 (plain); histogram
// count cursor 836; common mask publication 798; shared mask spread 881; complete add-mask accumulator 817
// (fast).
// Frame 0xd4 versus 0xb4 and session/lookup homes remain. Machine-ID library copy 777; entry word histogram 855;
// shared rating observation 831; chained group clears 777; Boolean balance accumulation 766 kept at retail length;
// split lower-bound guard 777 (fast).
// Consistent player/group/type observations 854/832/847; player+group 886; player+type 828;
// group+type 948; all 833; full unsigned type 833. Original body and selectors restored.
// Round 155: retained native output-array bases, then group rated-count base: groups 847; identities 870; groups identities 889; ratings 913; groups ratings 863; identities ratings 912; groups identities ratings 864; group rated array 867. All restored.
// Identity/party/both/excess/identity-excess/party-excess/all test-result accumulation 897/869/856/772/888/861/848; all with logical identity 908 (fast).
// Original complete body restored; frame 0xd4/0xb4, stacked session and opening lookup expansion remain.
// minimum-result 808; maximum-result 814.
// spread-result 820; minimum-maximum-result 816.
// minimum-spread-result 813; maximum-spread-result 835.
// minimum-maximum-spread-result 820; switch-selector-results 766.
// Round 141: Native output/session/both object contracts 766 each; output-first pointer, output object,
// session object and both objects 766 each; readonly session 766. All original interfaces and call
// sites restored; frame/session/lookup remain.
// Round 134: all selector const pointers/const references/native values 766/766/1802;
// switch/field/flag const references 766/766/766;
// all mutable references/switch values 766/1079.
// Round 180 native short party
// extrema/spread/population/extrema-spread/extrema-population/spread-population/all, then word population
// 901/797/766/904/904/796/904/766 (fast); all restored. Frame 0xd4/0xb4 and protected opening lookup remain.
// Native selector case declarations: team cases first in capacity/teams/both/
// imbalance/capacity-imbalance/teams-imbalance/all 766/798/798/765/765/815/815;
// all three reversed 814. One-point forms rejected; original selectors restored.
// Round 173: Independent all/eligible histograms word/word 766, word/dword 826, dword/word 829,
// dword/dword 844; each with machine-ID phase scope 766/826/829/844. Dword forms recover frame 0xb4
// but worsen code-plus-extent 765 to 784/783/797. Frame 0xd4 versus 0xb4, stacked session and
// protected opening lookup expansion remain. Original complete body restored.
// Group zero-store orders, five combinations 766; initial extrema-store orders, three combinations 766.
// Available, first, last, spread, party count, team count, team size and combined
// party-boundary slot names 766 each (fast); original names restored.
// Round 380: Shared capacity height/product/both cases 766/877/876; team NONE/width/both cases 900/937/940; shared imbalance cases 936; all three selectors 963. Original selectors restored.
// Round 245: Current balance graph result byte/short/long/dword 784/841/841/841;
// paired group-decision domains 784/844/847/847. All original Boolean carriers restored;
// frame/session/lookup remain.
// Round 169: Admission/identity/excess result-join subsets 815/778/827/789/859/803/785;
// all joins with entry result 785. Original workspace lifetimes and returns restored;
// frame, session convention and opening lookup expansion remain.
// Round 220: Native dword histogram with forced capacity/teams/both/imbalance/
// capacity-imbalance/teams-imbalance/all switch selectors/all seven selectors
// 863/844/863/844/863/844/863/863. Frame 0xb4 recovered; original table and selectors restored.
// Round 174: coordinated count-balance/addition inline and noinline summaries,
// each boundary and four paired contracts, 766 each; all declarations restored.
// Frame 0xd4/0xb4, stacked session and protected opening lookup remain.
// Round 389: independent player/peer, machine/member and party induction identities,
// all seven subsets, then entry declarations for all five counters: 766 each (fast).
// Original counter names and declaration lifetimes restored; frame/session/lookup remain.
// Round 261: explicit initial histogram memset with word/short/long/dword cells
// 820/820/844/844; each with byte balance argument 871/871/870/870. Original clear and cells restored.
// Round 414: type-four-first conditional minimum/maximum/spread selectors, each pair
// and all three 766 each; all with type-five-first limited predicate 803 at 2832/2828.
// Original selectors, predicates and complete body restored.
// Y423: Balance-call-first logical result with independent all/eligible word/dword
// histograms 768/824/821/831; bitwise result 766/829/826/844 fast (control 766).
// Native dword workspaces recover frame 0xb4 but regress; original body restored.
// DL196: input group/rating/machine-user base subsets
// 853/855/907/856/850/855/856; all bases with admitted member-rating observation 856.
// Original executable body and all supporting contracts restored.
// T47: Uniform session-state observations / membership maximum selection / flattened
// complete type dispatch subsets 766/766/766/888/888/888/888; all with dword histogram
// 931. Original body, selectors and all protected declarations restored.
// Round 40 (lane 13, fast): the opening through the matched accessors (get_value_49c8, get_data_4a00,
// network_session_get_maximum_players) 766 (same code, kept: their bodies were written out here). Ours
// calls the capacity switch (this file's helper, or 0x193300) out of line where retail inlines it (jump
// table), and inlines whichever 0x192e60 call comes first: the getter called in the player loop 857
// (top inlined, loop called); the capacity helper `__forceinline` 906 (2872 bytes); both 859 at 2828 bytes
// with retail's seven out-of-line calls but top/loop reversed; that with a long histogram 869 (frame 0xb4,
// 2792 bytes); the matched accessors 0x193440/0x1933d0/0x1933a0/0x193400/0x1934d0/0x1934b0/0x193470 for
// this file's helpers 904 (0x193300 too) / 840 with the capacity helper forceinline (2828 bytes, aligned
// 447 against 515) / 869 with the loop getter; every helper `__forceinline` 906, with the loop getter 859.
// Round 285: three multi-use pointer-home names independently and five joint lexical
// orders 766 each; original pointer names, workspaces and body restored.
// Round 333: Uniform identity memcpy/memmove with word cells 766/855, dword cells 844/876; scoped
// ID counterparts 766/855/844/875. Frame/session/lookup remain; original transfers restored.
// M287: Existing matched minimum/maximum/team selectors in seven subsets,
// all with the existing limited selector:
// 808/814/906/816/921/899/910/910. Original private selectors and body restored;
// frame/session/initial lookup expansion remain.
// Round 310: Native variant-byte flag/spread and identity-byte layout subsets 1..7 766 each; all
// with dword histogram 844. Original actual layouts, histogram, selectors, protected lookup and
// complete body restored; frame/session/lookup remain.
// M299: Native short identity/player/group induction subsets
// [871, 863, 865, 873, 881, 886, 885], all word 885. Original long counters restored.
// Round 136 (m3 lane 6, fast): the loop's variant check through the existing 0x192db0 876 (2768 B; that call stays
// out of line); through 0x192e60 857; 0x192e60's own body calling 0x192db0 766 (same code everywhere); 0x192e60 as
// a ternary or as if/else with no default 908 (60 B, and 0x63220/0x73ca0 then inline it, 112/140). LTCG's inline
// choice follows 0x192e60's compiled size, so retail's out-of-line top call has to come from this function's side.
// Also round 136: `bool result = true;` declared first 766 (same code).
// M302: Independent all/eligible phase cells byte/word, word/byte, byte/byte,
// byte/dword, each aggregate/library first clear: 823/830/816/826/831/839/835/850.
// Original word workspace and both populations restored; frame/session/lookup remain.
// M312: Actual capacity/team selector interior case priorities, five capacity/two team/one joint:
// 766/766/766/766/766/766/766/766. Original body restored.
// Lane 14 r53 (fast): the variant lookup after the summary read 803; after the capacity 942 (2732 B, aligned 695 from
// 750: session then arrives in ECX and 0x73530 reads 1); the variant named on its own line or tested at once 766.
// The memset and result ahead of the opening lookups 926 (2736 B, aligned 779).
// Diagnostic, not kept: 0x192e60 pinned out of line gives retail's head, session in EAX and 0x73530 byte for byte,
// but this function 942 (2700 B) since the capacity switch then stays a call where retail has it inline. So retail's
// inline choices here are call out of line, capacity inline; ours are the reverse pair.
// M334: Current Boolean-balance/word-workspace graph with existing team/minimum/maximum/spread/
// limited/imbalance selectors forced inline, then all party bounds and all except capacity:
// 766/766/766/766/766/766/766/766. Original inline contracts restored; frame/session/lookup remain.
// Lane 14 r55 (fast): retail's player loop is the matched 0x63220 (session_summary_get_player_value) expanded: its
// MAX evaluates 0x1931a0 twice (the inline loop, then the call), with 0x631f0 and 0x192e60 inline inside it; the body
// here is that function written out. The call to 0x63220 1097 (2524 B: our link keeps it out of line; the function
// then returns with ret 4 as retail); with a __forceinline declaration here, or `inline` on 0x63220's definition, the
// same; diagnostic only, /arch:SSE on 0x63220's file the same. The clamp as a max of 0x1931a0 908 (2748 B, both calls
// out of line); the highest rating through 0x631f0 964 (2684 B); the loop variant through 0x192e60 plus that max 987;
// through 0x192e60 plus 0x631f0 1011. BLOCKED by our link not inlining 0x63220 here.
// Lane 18 r41 (fast = plain at the base): ours calls 0x193300's twin for the capacity and inlines the top 0x192e60
// (two 0x1934f0 calls), retail the reverse. The player loop through 0x63220 with the capacity switch forceinline 1033
// (2592 bytes: capacity inline, 0x63220 still called, top 0x192e60 still inlined, ret 8); adding_group declared
// beside result 833; the loop getter through 0x192e60 with the top lookup after the summary read 887 (2756), plus the
// capacity switch forceinline 858 (2828); adjusted seeded from the rating local 811. Diagnostic: `#pragma
// auto_inline(off)` around this function 766 (no effect on the link's inline choices).
// Round 146 (m3 lane 5, fast; body unchanged, 0x73530 is the target): the session takes EBP (so the stack) because the
// output pointer has EBX, the state ESI and the inlined getter's pointer EDI. The output pointer's address taken 766, read
// through its address 766; none of the loop-getter, capacity and long-histogram combinations gives the session EAX. Diagnostic,
// not kept: the top getter call inside `if (1)` or a constant-true local test stays out of line with retail's head, session
// EAX and 0x73530 byte for byte, 942 (2700 bytes), with the capacity helper force-inline 911 (aligned 471), plus the
// loop getter 956, plus a long histogram 915 (frame 0xb4); `do {} while (0)` or a bare block around the call 766; the call in
// both arms of the state test 915, with the capacity helper force-inline 856 (2828 bytes; the NONE arm folds, so not
// retail's shape). A natural enclosing test that emits no code is the lead.
// Y561: Existing capacity/imbalance/party-mode provider subsets 1..7,
// then all plus limited provider: 766/903/903/766/766/903/903/903.
// Original selectors/workspaces restored; frame/session/lookup remain.
// DL255: Direct descending group/initial-histogram/validation ordinals, subsets 1..7,
// then separate reverse native ID transfer: 831/794/831/917/852/824/852/845. NOT kept: all regress,
// frames 0xd4/0xd8 versus 0xb4 and stack ingress remain. Original complete body,
// histogram phases, selector contracts, observations and call operands restored.
// M359: Read-only receiver contracts on capacity/teams/minimum/maximum/spread/limited/
// imbalance selectors, individually then all: 766/766/766/766/766/766/766/766.
// NOT kept: frame/session/lookup unchanged; original complete helpers and body restored.
// DH333: Standard player extrema/member maximum/histogram clears, seven subsets
// 824/836/861/828/829/848/825; typed three-word identity transfers 895. Frame 0xd4/0xb4
// persists. NOT kept: regressions; original word table, observations and complete body restored.
// M361: Immediately overwritten maximum/minimum/average defaults elided in seven subsets, then
// success declared at its first test region:
// 771/771/771/776/771/771/851/851. NOT kept: no eligible byte match or supported closer.
// Original initializations and full body restored; frame/session/initial lookup remain.
// M363: Real summary or summary/count admission owns the opening query, early-return
// or positive-body forms: word 954/954/954/954; dword 982/982/982/982. NOT kept:
// frames 0xd8/0xb8 versus 0xb4, late lookup and session ECX; caller reduced 8 -> 1.
// Original complete body restored; frame/session/initial lookup remain.
// M366: Closed ID/initial/eligible histogram phase lifetimes, six new word-table subsets 766;
// full dword scopes 849/2780 bytes, scoped word first CRT clear 820/2812 (retail 2828).
// NOT kept: no eligible ingress/lookup repair; original complete body restored; dword frame alone is insufficient.
// M370: Complete initial-admission truth bool/byte/short/long, rejection then acceptance,
// all 948 at 2956/2828 bytes. NOT kept: no frame or opening lookup recovery; original
// full gate, body and selectors restored. Frame 0xd4/0xb4 and stacked session remain.
// M372: Plain while identity/player/group traversal, seven phase subsets 766;
// all plus initial histogram while 907, 2764/2828 bytes, frame 0xd8/0xb4. Original
// loops/body restored; frame 0xd4, stacked session and initial lookup remain.
// Round 148 (m3 lane 6, fast): `inline` on 0x192e60 766, on 0x1934f0 766, both 766. Player loop through a call to 0x63220:
// forceinline on its definition 1032 (2588), `inline` on its definition 1097 (2524), with `inline` on 0x192e60 1097; each gives
// 0x73530 its match (session in EAX, ret 4), but a score rise is not kept: held lead. Result first and capacity before the summary 785.
// M377: Whole native ID/output-identity library transfers before/after the
// call-free group phase, singles and joint placements: 937/937/838/831/986/957/986/957.
// NOT kept: all regress and shorten; ID transfers shrink frame to 0x50 rather
// than native 0xb4. Original element copies, arrays and complete body restored.
// M392: Native initial reject scopes after gate boundaries 1/3/1+3/1+2/1+4/2+3/1+2+3/all: 766/766/766/766/766/766/766/766.
// NOT kept: no native ingress/frame/lookup recovery; original short-circuit guard restored. Original complete body restored.
// Round 148 (m3 lane 6, fast): `inline` on 0x192e60 766, on 0x1934f0 766, both 766. Player loop through a call to 0x63220:
// forceinline on its definition 1032 (2588), `inline` on its definition 1097 (2524), with `inline` on 0x192e60 1097; each gives
// 0x73530 its match (session in EAX, ret 4), but a score rise is not kept: held lead. Result first and capacity before the summary 785.
// M3 lane 12 r93 (fast; 0x73530 8 throughout): the capacity switch with grouped case labels (1-2 height, 3-5 product)
// 876 (2852 bytes: the switch now inlines as retail's jump table, but the top 0x192e60 call still inlines); that with
// the loop's variant through 0x192e60 864 (2804 bytes: the loop call stays out of line, the top one inlines, the
// reverse of retail); that with the player value through 0x63220 1067 (2556 bytes, 0x63220 still out of line); the
// team-count switch grouped alone 940 (2704 bytes); the capacity helper with external `inline` linkage 840 (2828
// bytes). Our link inlines the first 0x192e60 call site in source order and keeps 0x63220 out of line.
// M3 lane 4 r167 (fast, 13 s; the one-file link reads 943 because it keeps the top call out of line, so it is no judge here): retail's top
// call stays out of line only when its site's frequency is lower than the entry block's. Written as an always-true ternary (no code, diagnostic)
// 942 (2700 bytes, 0x73530 byte for byte); the whole body in the positive arm of the admission test 815 (2868 bytes), as the else arm of
// `result = false` 815, plus the out-of-line top call 904 (2740 bytes). The player loop through a call to 0x63220 1097, with the out-of-line
// top 1145 (2476 bytes), plus the capacity helper forced inline 1106 (2512 bytes), in the positive arm 1061/1109/1070: 0x63220 stays a call in
// every form, so retail's frequency there comes from something else. The top lookup through a one-line inline wrapper, inline or forced,
// with a result local: 766 (no effect); `__assume(session != NULL)` first 766; the lookup after the capacity 942 (2732 bytes). The written-out
// loop passes `lower` to 0x1931a0 where retail passes `highest` (ECX still holds it at the call); passing `highest` 820 (2836 bytes).
// M3 lane 12 r93 (fast; 0x73530 8 throughout): the capacity switch with grouped case labels (1-2 height, 3-5 product)
// 876 (2852 bytes: the switch now inlines as retail's jump table, but the top 0x192e60 call still inlines); that with
// the loop's variant through 0x192e60 864 (2804 bytes: the loop call stays out of line, the top one inlines, the
// reverse of retail); that with the player value through 0x63220 1067 (2556 bytes, 0x63220 still out of line); the
// team-count switch grouped alone 940 (2704 bytes); the capacity helper with external `inline` linkage 840 (2828
// bytes). Our link inlines the first 0x192e60 call site in source order and keeps 0x63220 out of line.
// Round 218 (m3 lane 3, fast; masked = register/stack-masked aligned line pairs x2, control 422): the top lookup
// guarded by `variant_index != NONE ? ... : NULL` (a test retail does not have; diagnostic) 930 (2716 bytes, masked
// 406): the call stays out of line, the session arrives in EAX with retail's head, and 0x73530 matches byte for byte,
// but the capacity helper stays a call; with the capacity case labels grouped 940 (2732 bytes: the seven out-of-line
// calls are retail's set, the capacity switch inlines but as compares, not retail's table, and the early exit jumps to
// the shared tail where retail has its own `result = false` epilogue); that with a long histogram 928 (2700 bytes, masked
// 376); grouped labels and a long histogram without the guard 850; the early exit as `result = false; return result;` 766
// (same code). Lead: retail's call site is out of line with no guard, so its inline choice comes from elsewhere.
// Round 103 (m3 lane 9, fast): the player value through a call to 0x63220 1097 (2524 bytes: 0x63220 stays a call, the top
// 0x192e60 lookup still inlines, and the session then arrives in EAX with `ret 4`, so 0x73530 matches); with an `inline`
// declaration of 0x63220 in this file 1097; a file-local inline helper of 0x63220's shape 1097 (it stays a call too, and still
// does with the body cut after the player loop);
// a `__forceinline` declaration before 0x63220's definition (diagnostic) 1032 (2588: 0x63220 inlines but its own
// 0x192e60/0x631f0/0x1931a0 calls stay out of line, and 0x6e910 then inlines it, 0 -> 155); the loop's availability test through
// the matched 0x193f50 857 (2804, it stays a call); both early exits as `result = false; return result;` 766 (same code).
// MiniMax I (11-10): no new form, no lower score; retail's party histogram is 16 dwords at frame+0x44, cleared twice with `rep stosd` and indexed as `mov ebx,[esp + eax*4 + 0x40]` with the count-1 folded into the displacement, so our word cells and the 0xd4 frame stay (the dword cells reach retail's 0xb4 frame but score 844), and the session ingress and the inlined lookup remain the only differences.
// Round 103 (m3 lane 16, fast with 0x73530 (8 throughout), 0x63220, 0x192e60, 0x1934f0 and 0x1931a0 matched): the admission
// test with `!variant` first 766, with `!summary || !variant` first 766, with the capacity compares written capacity-last 766, with
// `capacity < summary->player_count` 766 (all four the same code); the type-5 machine scan ending in `break` once a match clears
// the result 893 (2764 bytes). The top 0x192e60 call's inline choice is the cause; it stays a flags lead (this file is /arch:SSE).
// Round 66 (m3 lane 2, fast; 0x6fa60, 0x63220 and 0x192e60 stay matched, 0x71730 426 throughout): retail makes seven calls here
// (0x192e60 at the top, 0x1931a0, 0x193250, 0x1932c0, 0x1934f0, 0x91e30, 0x91f00) and inlines everything else, the
// matched ratings accessors, the capacity switch and 0x63220 included. In retail the matched 0x66050 also keeps 0x192e60 out
// of line at an entry-block site (after another call), and 0x705f0 at a guarded one; the matched 0x6fa60 drops its call to
// this function in both builds (result and output unused); retail's 0x73530 pushes the output before setting EAX to the
// session (no reorder evidence); retail keeps the type-5 machine flag as this body does. On 766: the player value through
// the existing 0x63220 and every other helper through its matched accessor (0x193300, 0x193440, 0x1933d0, 0x1933a0,
// 0x1934d0, 0x193400, 0x1934b0, 0x193470) 1127 (2492 bytes); the same with this file's capacity helper kept 1127; that
// with the capacity labels grouped 1101 (2524 bytes); the accessors without 0x63220 and the capacity helper kept 904 (2744);
// that with grouped labels 851 (2808 bytes). Re-measures: the 0x63220 call alone 1097 (2524 bytes, 0x73530 matches); the
// accessors alone 904. Diagnostic, not kept: `#pragma inline_depth(255)` with the 0x63220 call 1097 (no change), so inline
// depth does not keep 0x63220 out of line. Blockers left: the link's inline choices, and 0x63220 staying a call here.
// Round 226 (m3 lane 3, fast, control 766, 0x73530 8): the player loop written as 0x63220's body with its calls (0x192e60 for
// the variant, 0x631f0 for the group's highest rating, a two-evaluation max of 0x1931a0) 1032 at 2588 B: 0x73530 matches (the
// top 0x192e60 call stays out of line), but none of the four loop calls inline (retail inlines 0x192e60, 0x631f0 and the first
// 0x1931a0 there); with a forceinline redeclaration of 0x631f0 here 1032 (no effect); with the capacity helper forceinline 998
// (2656 B, the top call inlines again, 0x73530 8); with forceinline redeclarations of 0x192e60 and 0x1931a0 as well 998.
// Round 69 (m3 lane 15, fast): the capacity helper with grouped case labels and external `inline` linkage together 876
// (2852 B, 0x73530 8: the switch inlines as a table, the top call still inlines). Our link inlines only the first direct
// 0x192e60 site here, and retail's one inlined copy is inside the inlined 0x63220, which fits one inlined copy of a callee
// per caller; 0x63220 never inlines in this link, so that cannot be tested from this function. No natural no-code test
// fits the top call: retail calls 0x192e60(-1) on the invalid-state path with no compare. Retail's out-of-line 0x63220
// itself calls 0x192e60, and so do matched 0x741f0, 0x73ca0, 0x596d0 and 0x19a0c5, all from files built without /arch:SSE
// (or /O1, /Ob1), so retail inlines 0x192e60 only inside the copy of 0x63220 it inlines here. This function's retail
// code has no float instruction, so its build's /arch cannot be read from it. Lead for the flags owner (not tried): this
// file is /arch:SSE like 0x192e60's, 0x63220's file is not; a non-SSE build of this body may keep the top call out of line
// as 0x741f0's does and let 0x63220 inline.
// Round 91 (m3 lane 1, fast with 0x72db0, 0x71730 and 0x192e60): the top lookup through a file-local inline wrapper of
// 0x192e60 766 (the wrapper and 0x192e60 both inline: call depth is not what keeps retail's call out of line); with the
// capacity helper's case labels grouped (re-measured 876, 2852 bytes, the switch then inlines as retail's table), the top
// lookup after the capacity read 850 (2836), after the summary read 869 (2844), that after-capacity form with the loop's
// variant through 0x192e60 844 (2788: the top call inlines and the loop call stays out of line, retail's reverse), and
// (diagnostic, not keepable) an `__assume` on the index ahead of the lookup 876 (no effect on the inline choice); this
// function with its helpers and records moved up to just after the identity records, ahead of 0x7ed20, 766 (same code,
// the file's 21 other functions unchanged). Body restored.
// m3 lane 2 r70: no new form run. The register-masked aligned diff (142 blocks, masked 348) is the session's stack ingress, the
// capacity switch kept as a call (retail inlines it as a jump table) and the register homes that follow; every natural spelling
// of the top lookup, the player loop, 0x63220 and the capacity helper is listed above. Retail inlines 0x192e60 here only inside
// its inlined copy of 0x63220, whose file (network_session_membership.cpp) is not /arch:SSE, while this file is; every file that
// keeps a 0x192e60 call out of line in retail (0x741f0, 0x66050, 0x705f0) is non-SSE too. BLOCKED on build flags (the user's
// decision; not tried, no flags diagnostic run).
// Then five local forms (fast, control 766, aligned 750, masked 348): this file's party minimum/maximum/spread copies written as
// the matched accessors 0x1933d0/0x1933a0 are (`long result = 0;` then if/else-if, one return) 820 at 2792 bytes (aligned 601,
// masked 343: every inlined copy now has retail's `xor` first and `cmp byte [ebp+0x604], 0`); with the teams and imbalance
// copies as the accessors' switch-with-result form too 908 (2744, masked 494); that with `long histogram[16]` 903 (2712); the
// switch forms alone 903 (2764); the party forms with `long histogram[16]` 830 (2760 bytes, masked 313, frame 0xb4 as retail;
// first difference +0x7). 0x73530 stays 8 and every matched caller and callee stays matched in all five.
// M3 lane 12 r114 (fast with the file's 22 functions, 0x73530 (8 throughout), 0x63220, 0x192e60, 0x1934f0 and 0x1931a0, control
// 766 [masked aligned 486, register-masked 267]): `excess` as a zero default raised by an if 778 (2812 B); the rated-count tail
// with the division arm first 774 [491, 272]; the add loop's minimum as a 1 default replaced by an if 774 (2816 B); the imbalance
// zeroed before the team block instead of in its else 779 (2812 B) [555, 351]; the inner add-mask test without its `type == 3 ||`
// (never true inside `type == 2 || type == 4`) 902 (2764 B: the smaller body moves the link's inline choices, so the test stays).
// Re-measured: the type-5 machine scan returning false from inside the loop 893 (2764 B, the listed `break` form's numbers).
// m3 lane 3 r233 (fast, control 766 = full; register-masked aligned 343). Diagnostic (compiler setting, reverted at once):
// this file without /arch:SSE plus the player loop through a call to 0x63220 1097 at 2524 bytes, the same as with /arch:SSE:
// 0x63220 still stays a call, so the SSE mismatch between this file and 0x63220's is not what keeps it out of line (lane 14
// r55 already found /arch:SSE on 0x63220's file changes nothing). Forms: the balance call's party flag passed as the
// expression, no `use_parties` local, 858 (2812 B); the two identical team-type tests merged into one block 909 (2756 B);
// the rated extrema as `if (rating > max) max = rating;` statements 818 (2812 B); the party spread and team tests joined
// into one `||` test 907 (2764 B); `available` computed just ahead of its first use 821. Body unchanged.
// m3 lane 16 r109 (fast, 0x73530 8 throughout unless noted): the write-only machine-id copy dropped 937 (2700 B); the capacity
// test through the existing 0x193300 766 (same code), with a forceinline redeclaration 766; that with the top lookup after
// the capacity read 942 (2732 B, 0x73530 1); 0x6fa60's ratings buffer without `__declspec(align(8))` 766. Body unchanged.
// Round 76 (m3 lane 2, fast, control 766 / 0x73530 8; all restored): output cleared first 815; the top lookup inside the
// `||` validity test 954 (2700 B; 0x73530 1, session in ECX); the loop's lookup through 0x192e60 at the loop body's top level
// 930 (2716 B; 0x73530 matches: the inliner gives its one copy of 0x192e60 to the hotter loop site, so the top call stays out
// of line as in retail, whose copy sits inside the inlined 0x63220); the variant index by an explicit state test 766; the
// validity test split in two 766. Diagnostic (flags, not kept): this file without /arch:SSE 836, the top call still inlines.
// m3 lane 14 r89 (fast with 0x73530, 8 throughout; control 766, aligned 750, masked 348): the party loop's `last = count;`
// ahead of the `first == NONE` test 766 (one row differs; masked 350); `out->player_count` stored ahead of the three NONE
// defaults 851 (2804 B); the player loop's second-rating copy ahead of the first 766 (masked 353); the group loop's
// identity copy ahead of the three counter clears 766 (aligned 747, masked 340); the add loop leaving with `if (count >
// available) break;` 766 (same code). The inline choices above stay the cause.
// MiniMax A (11-13): no new form, no lower score (766): the first difference is still the stack ingress and the capacity switch, which retail expands as a jump table and this link keeps as a call, and the player loop, which retail inlines (0x63220 with its 0x192e60 call) and this link does not; the register homes follow from that choice.
// Round 81 (m3 lane 15, fast with 0x73530, 0x63220, 0x192e60, 0x1934f0, 0x1931a0, 0x631f0, 0x6e910 and the accessors, all unchanged;
// control 766, aligned 515). New cause: this link's inline choices follow each call site's static frequency, and every early exit
// ahead of a site halves it. Measured on this body: a small same-file helper called from the player loop inlines only when nothing
// in it would inline in turn (a trivial body, or one call to 0x1931d0 or 0x193250: 1109/1096/1098); with a four-test body, or one
// call to 0x1931a0, 0x1932c0, 0x193300, 0x1933d0, 0x193440 or 0x1934d0, it stays a call (1097 each), and so does the real 0x63220
// (1097; plain or `inline` same-file copy of its shape 1079, forced 1033 with its four calls left out of line). That helper called
// ahead of the opening test inlines (948), after the player loop it does not (868). The opening test cut to n cheap early exits
// (diagnostic): n = 0 or 1 inlines the real 0x63220 in the loop together with its 0x192e60, 0x631f0 and both 0x1931a0 (889/918),
// n = 2 or 3 does not (1027/976); in the written-out body n <= 3 inlines 0x1931a0 and 0x193250 (958), n = 4, 5, 6 do not
// (932/778/830). So retail's body cannot sit behind early returns, and retail's two failure exits do store false to the result
// byte and reload it (0x7e2ea, 0x7ea9a): `result = false;` joined to the one `return result;`. Written so (the opening test and the
// excess test set result = false, the type-5 scan under `result &&`, the rest under `if (result)`): 984 at 2948 bytes, 0x1931a0
// and 0x193250 inline; with the player value through the real 0x63220 947 (2920): it inlines with all four nested callees; with
// this file's copies replaced by the real 0x193300, 0x193440, 0x1933d0, 0x1933a0, 0x1934d0, 0x193400, 0x1934b0 and 0x193470, which
// then inline too, 900 (2896 bytes, aligned 566). That form still inlines the top 0x192e60, the second 0x1931a0 and 0x193250 where
// retail calls them, and calls 0x193300. The opening test split into `if (!summary || ... || !variant) result = false;` and
// `if (result && (capacity > 0x193300 || capacity < 0x1932c0)) result = false;` inlines both lookups (1034, 2984 bytes); as an
// else-if 900; with `!variant` moved to the second test 986. Diagnostic: the whole body under a constant-true test (every site
// halved once more) with that split gives retail's call set but for 0x631f0 (called here, inlined in retail) and 0x193250 (inlined
// here, called in retail): 843 at 2816 bytes, 0x73530 MATCH. Here 0x631f0 and the second 0x1931a0 always flip together, so one of
// them weighs differently in retail. No budget effect: 16 extra accessor expansions change no other choice. On the early-return
// body the loop lookup without its 0x1934f0 call 862, through 0x192e60 857, with no validity test 892; positive nesting or the
// failure arm first for the opening test alone 815 each (the base's inline choices). Compiler-setting probe (reverted): the 900 form
// without /arch:SSE 912, the same inline choices. Every form raises the score, so the body stays at 766;
// build/r81/lead_7e210_rejsplit1.patch and build/r81/lead_7e210_w1split1.patch hold the 1034 and 843 forms.
// P474: Standard player/machine/group identity copies forward 851/821/892;
// backward 851/868/892; full-byte equality/mismatch 889/888. NOT kept:
// regressions; frame/session/initial lookup remain. Original body restored.
// P481: Direct failure completion to the sole result return, bool/byte/word/long,
// original/entry true default: 785/785/808/808/801/825/803/826 (control 766).
// NOT kept: frame/ingress/lookup still differ and extents regress; original
// early returns, result, helpers and complete executable body restored.
// P484: Actual player-summary maximum/minimum/total/count scalar reductions
// 824/808/878/890; paired extrema 867, total/count 890, first three 865, all four 858.
// NOT kept: native per-player publications require equality; frames/extent/ingress
// still differ. Original field reductions, selectors, observations and full body restored.
// M3 lane 13 r91 (fast with 0x73530 (8 throughout), 0x63220, 0x192e60 and 0x6e910, all unchanged; control 766): the capacity
// helper's labels grouped with the loop's lookup through 0x192e60 at the loop body's top level 880 (2780 B: the capacity
// switch inlines, but the top call inlines again and the loop call stays out of line); round 81's single-exit form (the
// opening test and the excess test set `result = false`, the type-5 scan under `result &&`, the rest under `if (result)`)
// with the player value through 0x63220 and grouped capacity labels 998 (2952 B: 0x63220 inlines with all four nested
// callees, the top 0x192e60, both 0x1931a0 and 0x193250 inline too); the single-exit form with grouped labels and the
// written-out loop 1016 (2984 B); the 998 form with the matched accessors 0x193440/0x1933d0/0x1933a0/0x1934d0/0x193400/
// 0x1934b0/0x193470 for this file's copies (capacity kept as the grouped file helper) 956 (2928 B); that with the scan and
// the body nested as `if (result) { scan; if (result) { body } }` 920 (2928 B: the second 0x1931a0 now stays a call as in
// retail; the top 0x192e60 and 0x193250 still inline). Body unchanged.
// M3 lane 3 r242 (fast with 0x73530, 8 throughout; base 766): the player loop bounded by the summary's player count 845 (2812
// B); `result` declared after the validity exit 766 (same code); the group loop bounded by the summary's machine count 783;
// `first` declared before `last` 766 (same code); `available` computed from out's player count after the out stores 879 (2764
// B). Body unchanged.
// M3 lane 1 r104 (fast with 0x73530, 8 throughout): the output memset below the admission test 815 (2812 B); the type-5
// scan's exit as `return false;` 766, the machine-user compare as `memcmp(...) == 0` 766, the average as an explicit
// division 766 (same code each); the player loop's variant lookup hoisted above the loop 846 (2796 B). Re-measured: a
// `long` histogram 844 (frame 0xb4; the session still arrives on the stack in EBP).
// P501: Loop-owned rejection in machine validation, group maximum, rated-player reduction, party count, group mask
// and final admission, then complete graphs: 766/766/766/766/766/766/766/844. NOT kept: Seven graphs tie 766 and
// leave the ingress/frame/lookup unchanged; complete native-width table regresses to 844 and shortens away from
// retail. Every loop and table restored. Original complete executable body restored.
// M3 lane 3 r245 (fast with 0x73530, 8 throughout; base 766, ours `ret 8`/frame 0xd4, retail session in EAX/`ret 4`/0xb4):
// `result` declared first 766 (same code); the first histogram zeroing through memset 820 (2812 B); `spread`/`parties`
// ahead of `last`/`first` 766 (same code); the excess exit as `result = false;` 789 (2844 B); `adjusted` started from
// `rating` 811. Body unchanged.
// M3 lane 14 r97 (fast with 0x73530, 0x192e60, 0x63220; control 766): the loop's variant through 0x192e60 after the rating
// reads plus `long histogram[16]` 918 (2736 B; frame 0xb4 and the session in EAX as retail, 0x73530 matches, but the top call
// still inlines and the loop call and capacity switch stay out of line); with the capacity switch forceinline 868 (2788 B,
// 0x73530 8); with grouped capacity labels 888 (2768 B, 0x73530 8); the player value through 0x63220 plus the long histogram
// 1141 (2476 B); the 0x192e60 call first in the loop body plus the long histogram 937 (2704 B, frame 0xb0). Body unchanged.
// M3 lane 2 r86 (fast with 0x73530, 0x63220, 0x192e60, 0x1934f0, 0x1931a0; control 766, 0x73530 8), all with `long
// histogram[16]` (frame 0xb4 as retail): the top lookup after the capacity read 874 (2772 B, 0x73530 1); that with the
// loop's variant through 0x192e60 922 (2724 B, 0x73530 1); the top lookup after the summary read with the loop's variant
// through 0x192e60 908 (2724 B); the validity test split in two with the loop's variant through 0x192e60 901 (2740 B);
// the type-5 scan's early return dropped and the rest of the body under `if (result)` 862 (2788 B).
// Round 123 (m3 lane 16, fast with 0x73530 (8 throughout), 0x63220, 0x192e60, 0x1934f0, 0x1931a0 and 0x6fa60, all unchanged):
// the balance result as `if (!balance_teams_by_count(...)) result = false;` (retail's test/jne/store-al shape) 777 (2812 B);
// round 81's single-exit form rebuilt as control 984 (2948 B: retail's two failure exits store false to the result's home
// and reload it, a shared `return result;` duplicated into each exit); on it that conditional clear 981; plus the player value
// through 0x63220 924 (2916 B: 0x63220 inlines here, the top 0x192e60 and 0x193250 still inline, the capacity switch stays a
// call); plus grouped capacity labels 1001 (2952 B); the 924 form with `long histogram[16]` 901 (2888 B, frame 0xb4 as
// retail). Re-measured: the opening test as one inline admission predicate 948 (2956 B, M370's form). Body unchanged.
// MiniMax E (11-15): no new form, no lower score (766): retail's session arrives in EAX with a 0xb4 frame against our
// 0xd4, and that convention is fixed by the caller in a file I may not edit.
// m3 lane 5 r188 (fast with 0x73530, 0x192e60, 0x63220, 0x631f0, 0x6fa60, 0x1931a0, 0x1934f0, all matched throughout but
// 0x73530; control 766, 0x73530 8): the write-only machine-id copy declared inside the group loop 766 (same code, frame
// still 0xd4); the player loop's group-highest scan through the existing 0x631f0 (retail inlines it there) 964 at 2684
// bytes, 0x73530 MATCH (the session arrives in EAX, but the top 0x192e60 still inlines and 0x631f0 stays a call; not kept:
// a rise here; diff saved as build/r188/lead-0x73530-631f0-call.patch; applied by the coordinator 11-16, see the 964 line); that with `long histogram[16]` 984 (2640 bytes,
// frame 0xb4, 0x73530 MATCH); that with the loop's variant through 0x192e60 1011 (2620 bytes, 0x73530 MATCH, the top call
// still inlined); the player's group named before the written-out scan 766 (same code). Body unchanged.
// m3 lane 8 r176 (fast with 0x73530, 0x192e60, 0x631f0, 0x193300, 0x1932c0; control 964): the capacity copy forceinline 866
// (2800 B) but 0x73530 8 (the session on the stack, `ret 8`: the inlined top 0x192e60 takes EDI, so the session is reloaded
// from its slot); with `long histogram[16]` 894; the single exit 984 (2948 B); forceinline with `result` first 866; with
// the loop's variant through 0x192e60 957; all with 0x73530 at 8. Kept: the capacity test through the matched 0x193300 in
// place of this file's copy of its body, 964 (same code). Lead: the top 0x192e60 out of line with the capacity switch inline.
// M3 lane 7 r172 (fast with 0x71730/0x73530/0x6fa60/0x192e60/0x193300/0x631f0/0x63220; control 964, aligned 862; ours
// already returns with `ret 4`, the session in EAX). Behaviour: retail's second 0x1931a0 call in the player loop takes the
// group's highest rating (ECX, 0x7e4a9; it is 0x63220's MAX evaluating 0x1931a0(highest) twice), where this body passes
// `lower`, the first evaluation's result; the two differ when lower <= field_51c[lower - 1] < highest. Passing `highest`
// 966 (the extra `mov ecx, eax`: our called 0x631f0 returns the highest in EAX, retail's inline copy keeps it in ECX); the
// clamp as `adjusted > f(highest) ? adjusted : f(highest)` 990 (2652 B, both calls out of line). Re-measured: `long
// histogram[16]` 984 (2640 B, frame 0xb4). New: the top 0x192e60 after the summary and capacity reads 966 (0x73530 1).
// LEAD (loses 0x73530, so not kept; build/r172/lead-0x7e210-t7.patch in the m3-lane7 worktree): the single exit (the
// opening and excess tests set `result = false`, the rest under `if (result)`), the player value through the real 0x63220
// and `long histogram[16]` 924 (2892 B, frame 0xb4; 0x63220 inlines with its nested 0x192e60/0x631f0/0x1931a0 as retail);
// with the opening test split into an else-if 924 (same code); with the type-5 scan inside `if (result)` and the body under
// a second `if (result)` 914 (2900 B, aligned 763). In all three the top 0x192e60 still inlines (its pointer takes EDI) and
// `out` takes EBX, so the session goes to EBP and stays a stack argument: 0x73530 8, 0x71730 387 -> 402.
// M3 lane 13 r104 (fast with 0x73530, 0x192e60, 0x631f0, 0x63220, 0x193300, 0x1932c0, 0x1931a0, all matched throughout;
// control 964, both `ret 4`): the clamp as retail's two-evaluation max of 0x1931a0(highest) in place of the hand loop 990
// (2652 B); that with the loop's variant through 0x192e60 1032 (2588 B); the clamp's call passing `highest` 966 (re-measured;
// retail's ECX holds the group's highest rating at that call, so `lower` is a behaviour difference left for the reviewer);
// that with the loop's variant through 0x192e60 1011 (2620 B: the loop's lookup stays a call and the top one still
// inlines, the reverse of retail); the clamp as `adjusted > lower ? adjusted : 0x1931a0(highest)` 968.
// M3 lane 11 r112 (fast with 0x73530, 0x71730, 0x6fa60, 0x192e60, 0x631f0, 0x63220, 0x193300, 0x1932c0; plain confirmed
// 942; 0x73530 MATCH and 0x71730 387 throughout). Kept: the excess exit as `result = false;` (the existing `if (result
// && ...)` guards the rest; retail's exit at 0x7ea98 stores false into the result's stack byte and reloads it, which this
// form reproduces) 964 -> 942 (2716 B); its direct form `result &= excess <= available;` 954 (2700 B). On 964: round 81's
// single exit (opening test too, rest under `if (result)`) 984 (2948 B, 0x73530 8); that with `long histogram[16]` and
// memset clears 935 (2908 B, 0x73530 8); `long histogram[16]` with memset clears 964 -> 995 (2636 B). On 942: that long
// histogram 975 (2656 B); the opening exit as `{ result = false; return result; }` 942 (same code); the rest under
// `if (result)` after the type-5 scan (opening return kept) 951 (2704 B); the type-5 exit as `return false;` 942 (same
// code); `adding_group` declared beside `result` 889 (2764 B; a moved declaration, so match-only); the balance result as
// `if (!balance_teams_by_count(...)) result = false;` 902 (2764 B: retail's exact `test al, al; jne; mov byte ptr [esp +
// 0x13], al` after 0x91e30, but its direct form is main's `result &=`, so match-only); both 890 (2768 B). The same
// conditional clear with the excess exit left as `return false` 917 (2736 B).
// Deep round 410: existing inline upper-capacity selector 852; selector after summary admission
// 852; validated count through remaining capacity 942; selector and validated count 900;
// separate capacity rejection branches 942; const index and variant pointer 942; result
// initialized after admission 901; late result and inline selector 846. NOT kept: inlining the
// existing upper-capacity selector reaches 852, and with the later result 846. Both forms stack
// the session and lose the 0x73530 caller in preview. The later result alone reaches 901 with
// the caller still exact, but initializes the result after validation where retail stores it
// before the output clear. The 0xb4 workspace and out-of-line opening lookup still differ.
// Round 455: overlaid native workspace, both memset clears 975, overlaid native workspace, first range
// clear 960, overlaid native workspace, second range clear 970, overlaid native workspace, both range
// clears 959, overlaid native workspace, first counted clear 971, overlaid native workspace, second counted
// clear 969, overlaid native workspace, both counted clears 959, Independent native workspace, both range
// clears 959. The native-width forms recover frame 0xb4 and shorten the body to 2656–2688 bytes against
// retail's 2828. The opening lookup still expands. All scores rise. Restored the original machine-ID and
// histogram storage and call sites.
// Both histogram passes with a group-size pointer and signed remaining count 871 kept (plain). Identity
// remaining count/end pointer 942/941; all-group/eligible-party word passes 947/937; all-group/eligible-
// party/both dword passes 969/997/936. NOT kept: 941, 937 and 936 each gain fewer than eight.
// Round 418: Outer source-ID/source-identity/destination-identity cursors and their pairs
// 877/902/871/900/870/873, all three 873, all with dword histogram 918. NOT kept: the one-point lead leaves the
// entry unchanged, and the native-width table allocates 0xb0 and shortens the body.
// Round 605. The 0xd0 frame still exceeds 0xb4 and the entry variant lookup still expands. Per-group total,
// rated-count and average pointers 871/871/878. All three 852 (NOT kept: only the combination gains and retail
// advances the counters at a shared stride). Player group, rating and identity cursors 916/931/902. Machine ID
// destination cursor 969.
// shared histogram group count 871; shared group count from summary phase 879; count snapshot with
// native histogram 936; group sizes and count for histograms 871; native histogram with shared size
// source 936; scoped ids with native width and shared count 936; native histogram bucket addresses
// 936; native buckets with shared group count 936. NOT kept because the equal-width controls tie and
// the dword forms shorten the body and raise its score.
// Paired machine ID cursors, paired group identity cursors, both, and machine ID destination ordinal:
// 869/873/881/935. The same forms with dword histogram cells: 931/917/921/996. NOT kept: the two-point
// gain is below threshold, and the 0xb4-frame cursor ordinal shortens the body to 2636 bytes.
// Separate machine success byte 948. Separate invalid-machine byte 947.
// Grouped summary and capacity guards 871. Result from initial admission 1014.
// Admission failure through result 871. Chained group-mask clear 871.
// Group decision from admission tests 899. Group decision inside party mode 896.
// Separate machine-validation bytes shorten the body to 2704 bytes. Initializing the result from admission
// grows it to 2952 bytes and changes caller 0x73530 from matched to 8 in preview. The other forms tie or
// regress. The opening call and the ID/histogram frame layout still differ.
// The separate histogram keeps the frame at 0xd0, and the opening variant lookup still expands.
// Group range ends for all/eligible passes 886/886; skip other groups 871;
// per-group player-count snapshot 957; spread from count before last update 907;
// conditional first accepted size 871; counters cleared before ID copy 871;
// two-field session ID copy 867; admitted rating before flags 910; one team setup gate 908.
// NOT kept: the two-field ID copy gains four and shortens the body to 2748 bytes.
// Admitted player count for availability or also output count 947/908; mode before the minimum or both capacity tests 883/883.
// Early mode with carried count 927/899; named capacity bounds with carried count 908/927.
// NOT kept: frame and opening lookup still differ, and every form scores higher.
// native network id indexed copy 871; native network id cursor 969; opaque 64-bit id indexed copy 871; opaque
// 64-bit id cursor 969; native network id indexed copy with dword histogram 911; native network id cursor
// with dword histogram 1013; opaque 64-bit id indexed copy with dword histogram 911; opaque 64-bit id cursor
// with dword histogram 1013. The indexed copies with word buckets tie. Indexed copies with dword buckets
// reserve 0xb0 and score 911 at 2748 bytes. The dword cursor forms recover 0xb4 but shorten to 2612 bytes.
// All four cursor forms lose the matched 0x73530 caller in reduced checks. Opening executable source
// restored.
// Tried rating-loop identity cursors 946; first-rating cursors 906; identity and first-rating cursors 910; group
// and adjusted output cursors 907; identity and group outputs 909; first ratings and group outputs 929; all
// rating-pass cursors 916; all rating-pass cursors with dword histogram 947.
// NOT kept: The mixed cursor forms grow the frame and shorten the body. Dword histogram with all cursors reaches
// 0xc0 but still expands the opening lookup and raises the score.
// One indexed signed/unsigned dword ID and histogram workspace 959/959; advancing workspace
// 948; entry-sized library copy 936; paired ID cursors 968; ID snapshot 963; ID copy after
// counter clears 950; workspace scoped through party counts 959. NOT kept: every form moves
// the body farther from retail's 2828 bytes and scores higher. The opening lookup still expands.
// M3 lane 11 r119 (fast with 0x73530 (MATCH throughout unless noted) and 0x71730 (387); masked = aligned count with
// registers and stack offsets masked, base 416). Retail's long histogram shares the machine-id copy's storage (both at
// +0x34 of the frame, cleared with `rep stosd` of 16 dwords), so retail's frame has no separate histogram. Diagnostic: the
// top lookup guarded (`variant_index != NONE ? function_192e60(variant_index) : NULL`) 886 (2732 B, masked 370): one more
// test ahead of the call keeps 0x192e60 out of line as retail (round 146's finding again). Tried: the first histogram
// clear through memset 892 (2764 B); `long player_count` named for `available` and the output count 908 (0x73530 8).
// Lead: retail's inline party-bound code zeroes the result first and compares the flag byte in memory (`xor edx, edx;
// cmp ecx, 5; ...; cmp byte ptr [ebp + 0x604], 0`), the shape of the matched 0x1933d0/0x1933a0; the file's minimum,
// maximum and spread selectors rewritten that way (`long result = 0; if (...) result = ...; else if (...) result =
// ...; return result;`) give that code exactly, 894 (2728 B, masked 357); with the team-count and imbalance selectors
// in 0x193440/0x193400's default-first form too 916 (2724 B, masked 348). Not kept (the body shrinks, so the score
// rises), but it is retail's code: keep it once the inline choices (top lookup a call, capacity switch and 0x631f0
// inline) give back the length.
// Machine ID dwords split around group clears, after identity, or between the clears
// 867/929/867/867. Whole-ID block copy before group statistics 978. Separate ID loop before
// group statistics or before histogram 914/914. Split store with dword histogram 933.
// NOT kept: the four-point leads shorten the body to 2748 bytes, and the other forms regress.
// The opening variant lookup still expands and the frame still differs.
// Typed shared machine-ID and histogram storage (long/word cells): one shared histogram 936/892,
// separate overlapping histograms 936/892, first histogram overlapping 931/894, and second
// histogram overlapping 911/871. NOT kept: the full overlap reserves 0xb0 instead of 0xb4,
// the first variant lookup still expands, and no form matches.
// M3 lane 2 r108 (fast with 0x73530; control 871): `long histogram[16];` plus a memset at its declaration (retail's
// dword cells: 16-dword rep stosd at 0x7e66c/0x7e6a5, 4-byte increments) 936 (2716 B, frame 0xb0); `long histogram[16]
// = {0};` 911 (2748 B); the machine-ID copy loop in its own block 871 (same code); that block with the memset dword
// histogram 936; the top variant lookup moved after the summary and capacity 870 (2784 B; 0x73530 MATCH -> 1, not kept).
// Reading: retail calls the top 0x192e60 at frequency one (unconditional) and expands the colder 0x193300 and the loop's
// lookup, so the difference is the inliner's site choice, not a statement form here.
// M3 lane 7 r185 (fast with 0x73530, 0x71730, the team-balance callees and 0x192e60's/0x193300's file-mates; control 871,
// aligned 1016; both builds return with `ret 4`): re-measured on today's body, the loop's written-out lookup as a call
// to 0x192e60 1007 (2620 B, aligned 986), with a `__forceinline` declaration of 0x193300 here 1007 (the same code: the
// declaration does not expand it); the type-5 block's `if (!result) return result;` moved after the block 871 (same
// code); `inline` on 0x193300's definition 872 (2796 B, aligned 921: the capacity switch is then expanded here as in
// retail, but 0x705f0 and 0x72330 expand it too and lose their matches, 3 and 49), with the loop lookup through
// 0x192e60 997 (2636 B, aligned 941). Retail expands 0x193300 only at this frequency-1 site and calls it under the
// deeper tests of 0x705f0/0x72330, so the split is the link's inline threshold, not a source form.
// Inner lookup candidate held for validation, selected from validation, or cleared on failure
// 876/885/885. With the shared availability test 875/905/903, direct pointer publication with the
// shared test 885, complete nullable expression 871. NOT kept: the expression ties, and the other
// forms regress. The opening lookup still expands and no trial reaches the retail frame.
// Pointer/reference from the output clear 926/926, after machine admission 871/871.
// With dword buckets, clear-result forms 938/938 and admitted receivers 911/911.
// NOT kept: the clear-result dword forms recover frame 0xb4 but shorten the body
// and lose the caller in preview. The opening lookup still expands.
// M3 lane 12 r152 (fast with 0x73530, MATCH each time; control 871, both builds `ret 4`): the admission test as two `if`s
// (summary, count and variant, then the two capacity calls) 871; `bool result = true;` declared first 871; the variant
// declared, then assigned 871; 0x193300's result named for the second test 871 (all the same code); diagnostic, the output
// memset after the admission test 934 (2716 B).
// common countdown 871; common group size cursor 871; common countdown and cursor 871; dword cells with common
// countdown 911; dword cells with common cursor 911; dword cells with common countdown and cursor 911; dword
// cells with common traversal and two memset clears 936; scoped dword cells with common traversal and two
// memset clears 987.
// NOT kept: The shared word-cell traversal ties. Dword cells reserve 0xb0 and shorten the body. The scoped
// dword form reaches 0xb4, but changes the session ingress to the stack and shortens to 2652 bytes. All nine
// checked peers retain their opening measurements.
// Variant/summary names, index/capacity names and two complete entry name orders,
// each with word buckets 871/871/871/871 and dword buckets 911/911/911/911.
// NOT kept: word forms tie. Dword forms reserve 0xb0, shorten to 2748 bytes and
// raise the score. The opening lookup still expands.
// First population count before clear 871, population count shared across scans 871, indexed scans with shared
// count 885, dword cells with shared count 911, dword memset clears with shared count 936, machine IDs scoped
// before dword cells 911, separate dword histogram scopes with shared count 917, shared group-size base with
// dword cells 911. NOT kept: Changes to count lifetime tie or shorten the body. Dword cells bring the frame to
// 0xb0 and the scores to 911 or higher. The opening lookup still expands.
// M3 lane 16 r152 (fast with this file's functions, 0x193300's file, 0x73530, 0x71730, 0x6fa60, 0x63220, 0x631f0,
// 0x72330, 0x705f0 and 0x73360; control 871 with 63 others matched; plain confirmed). Kept: the clamp's call passing the
// group's highest rating, `function_1931a0(highest, rating_variant)`, 871 at 2780 bytes (one `mov ecx, eax` more, the
// same count): retail's call at 0x7e4a9 has that rating in ECX and the matched 0x63220, whose body this loop is, passes
// it too, so the earlier `lower` argument was a behaviour difference (lane 7 r172's reading), not a form. Tried: the
// balance result as `if (!balance_teams_by_count(...)) result = false;` 905 (2752 B); grouped case labels in 0x193300's
// own selector 925 (2896 B: the selector then expands here as retail's table, but 0x193300 itself shrinks to 26 bytes
// against retail's 52 and 0x72330, 0x73530, 0x1931d0 and 0x193250 change with it, so retail's selector has its five
// separate cases); 0x193250 with the upper-place selector written in both of its cases instead of the shared exit 868
// (2848 B: 0x193250 shrinks to 72 bytes against retail's 100 and this function then expands it, so not kept); the add
// loop's minimum as retail's three-way (`type <= 3 ? 1 : type == 4 ? field_5fc : height`, the arms behind retail's `cmp
// edx, 3` at 0x7eaea and `cmp edx, edx` at 0x7eaef) 872 (2784 B, register-masked aligned 269 against the body's 267).
// Complete positive admission, nested summary/capacity scopes, summary rejection with positive
// capacity, positive summary with capacity failure, or missing-summary rejection 871 each.
// Common admission result 886, positive machine-validation region 894, positive admission with
// dword histogram 911. NOT kept: five forms tie. The dword form reserves 0xb0 and is shorter.
// The opening lookup still expands and the upper-capacity selector remains a call.
// M3 lane 13 r126 (fast with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x631f0; control 871 at 2780 B, session in EAX
// and `ret 4` as retail, frame 0xd0 for 0xb4, 0x73530 MATCH): the player loop's value through the matched 0x63220 1012
// (2608 B, still called); the opening test as four separate early returns 871 (same code); the output cleared as
// `*out = s_matchmaking_ratings();` 862 (2800 B, but through a 0x364-byte temporary copied with `rep movsd`, frame 0x434,
// aligned 1020 against 1016: not kept); the player loop bounded by the summary's count 883 (0x73530 8); adding_group
// declared beside result 881.
// M3 lane 12 r159 (fast with 0x73530; control 871 at 2780 B, 0x73530 MATCH): the player value through the matched 0x63220
// re-measured 1012 (2608 B, 0x63220 stays a call); the single exit (opening test sets `result = false`, the type-5 scan and
// the rest under `if (result)`) with the player value through 0x63220 and `long histogram[16]` 844 (2852 B, frame 0xb4;
// 0x63220 inlines with its nested lookup, 0x631f0 and first 0x1931a0, but the top 0x192e60 inlines too and 0x73530 drops to
// 8); that with the top lookup after the summary and capacity reads 851 at retail's 2828 B (0x73530 1: the session then
// arrives in ECX, since no call sits at the entry); that with the capacity bounds in an `else if` 851 (same code); the
// original body with the loop's variant through 0x192e60 at the loop body's top level 949 (2700 B: the loop call stays out
// of line, the top inlines, the reverse of lane 2 r76's result on the older body). Diagnostics (restored at once): this
// file without /arch:SSE plus the 0x63220 call 1013 (no change in the inline set); the disabled 0x6d4c0 draft linked in
// place of its stub (with 0x6e910 listed so its file is in the image) 871 (no change). Retail's EAX session follows from
// the top call staying out of line (EAX carries its argument); every form above that expands it moves the session.
// Shared upper selector 865; split capacity gates 865, individual admission gates 865,
// named upper result 865. Dword cells 876, with both library clears 903, split capacity
// gates 876 and type retained across the lower check 876.
// NOT kept: the selector expands but the opening lookup still expands, and all eight
// move the session onto the stack and disturb the matched caller. The dword frame is 0xb0.
// Player-loop lookup nested at the range, population or enablement checks, at each pair, at all three, or at
// separate signed range bounds 871 each. The frame and both lookup boundaries remain unchanged.
// Early signed dword histogram declaration 936; adjacent ID and signed/unsigned histogram scopes
// 987/987; adjacent signed scopes with range fill for the first, second, or both clears 966/994/971,
// and counted fills 993; two independently cleared dword histogram scopes 936. NOT kept: adjacent
// scopes recover 0xb4 with the session still in EAX and shorten the body to 2652–2668 bytes. The
// opening lookup still expands.
// Dword bucket updates by explicit first/second/both assignments 911/911/911. Named first/second/both
// bucket indices 928/911/928. First or both bucket addresses 911/911. NOT kept: all shorten the
// body and increase the score. The frame reaches 0xb0 and the first variant lookup still expands.
// Histogram pointer endpoints for all groups, eligible parties, both with separate counts,
// or both with a shared count, word buckets 886/886/845/927, dword buckets 919/915/916/929.
// NOT kept: the lower word score replaces two retail signed countdowns with pointer tests.
// The opening lookup still expands and the upper-capacity selector still calls.
// M3 lane 2 r122 (fast with 0x73530, 0x192e60, 0x192db0, 0x63220, 0x66050 and 0x1934f0; control 871; body unchanged). The top
// 0x192e60 call is not this body's choice: (a) cut down to three lines (the index accessor, the call, a store and a return) this
// file still expands the lookup at the top, as do cuts after the type-5 scan (274 B), the player loop, the group loop and the
// party block; (b) the matched 0x73530 keeps the same depth-0 call out of line only inside its `#pragma inline_depth(0)` region:
// the same three-line body placed in that file outside the region expands it too; (c) seven spellings of 0x192e60 itself (calling
// 0x192db0, the tests written out, nested ifs, a named element pointer, early returns, a named bool, the current one) all leave
// the top expanded, three of them losing 0x192e60's own match; (d) one caller of this function removed (0x6fa60's dropped call)
// changes nothing; (e) flag diagnostic (reverted): the callee's file built without its SSE flag changes nothing here, in
// 0x73530, 0x63220 or 0x66050. So this link expands 0x192e60 at every depth-0 call site, where retail keeps it out of line at
// depth 0 in three functions (here, 0x73530, 0x66050) and expands it only inside this function's player loop: a link-wide
// inline choice, not a source form of this body or of the callee.
// M3 lane 11 r138 (fast with 0x73530; control 871 at 2780 B, session in EAX and `ret 4` as retail): the capacity
// test through an inline copy of 0x193300's five-case switch (retail expands that switch here: table at 0x7ec90) 865
// (2836 B, aligned 813, masked 465; the session then takes a stack home and 0x73530 drops to 8); that with `long
// histogram[16]` and a memset ahead of the first count 903 (frame 0xb0, 0x73530 8); the dword histogram alone 936;
// the opening test setting `result = false` with the rest under `if (result)` 1024 (2968 B: the loop then expands
// 0x631f0, both 0x1931a0 and 0x193250, 0x73530 8), with the switch 1117; the switch plus the loop lookup through
// 0x192e60 903; the loop lookup through 0x192e60 alone 1013. Diagnostics (restored at once): the switch with the top
// 0x192e60 kept out of line by a constant test 903 (aligned 798, masked 438, 0x73530 MATCH): the session keeps EAX
// once the top lookup is a call, and the call set then differs from retail only in 0x631f0 (called here, expanded in
// retail). Loop frequency decides the loop's set: the player value through 0x63220 stays a call with the opening
// test as returns (also with two of its five conditions) and expands with everything else when the test is a value
// or sets `result`; a test at 0x71730's call changes nothing.
// MiniMax B (11-20): no new form, no lower score (871): the frame is 0xd0 against retail's 0xb4 and retail calls 0x192e60 out of line where ours expands it; the histogram as a long array reads 911 and as a memset read 936, both worse than the kept body.
// M3 lane 16 r166 (fast with 0x73530, 0x63220 and 0x192e60, all MATCH unless noted; control 871 at 2780 B, aligned 1016).
// Retail's own 0x63220 calls 0x192e60 under its one test and retail's loop here has the lookup expanded (0x63220's body
// brought in), so retail expands that lookup only at loop depth. The top lookup through a file-local inline wrapper
// 871, forced inline 871 (same code: the wrapper folds and the lookup is still expanded); through an inline helper that
// reads the index into an out pointer 1009 (2624 B: the helper itself stays a call); the lookup's argument read from
// the session again 875 (2796 B); the lookup after the summary read only 858 (2796 B, 0x73530 lost, 8). Body unchanged.
// all-group read advance 871, all-group read advance with dword buckets 911, eligible-party read advance
// 870, eligible-party read advance with dword buckets 911, both reads advance 870, both reads advance
// with dword buckets 911, eligible-party reject after advance 870, eligible-party reject after advance
// with dword buckets 911.
// NOT kept: The 870 forms gain one point. Dword cells cut the frame to 0xb0 but shorten the body to 2748 bytes and raise the score.
// The 0xd0 frame exceeds 0xb4. The opening variant lookup still expands and the upper-capacity selector remains a call.
// M3 lane 2 r129 (h2m fast with 0x73530, 0x192e60, 0x192db0, 0x63220, 0x66050, 0x1934f0, 0x193300 and its three callers;
// control 871 at 2780 B; the session already arrives in EAX with `ret 4` as retail): a folded second test nested inside
// 0x192e60's valid arm (more written depth in the callee) 871 (the top lookup still expands; 0x192e60 still MATCH); the
// forceinline redeclaration of 0x193300 re-measured 871 (the capacity call stays a call); `inline` on 0x193300's definition
// 872 (2796 B, and the matched 0x705f0 and 0x72330 stop matching); diagnostic, an inline_depth(0) region around the top
// lookup statement 994 (2640 B: the top call stays out of line but the region turns off the body's other expansions);
// `result` declared ahead of the getter 871 (same code). BLOCKED on the link-wide inline choice for the top 0x192e60 call.
// M3 lane 13 r139 (fast with 0x63220, 0x73530 and 0x192e60, all MATCH; control 871): the type-5 scan returning false at
// the first match 887 (2768 B); the histogram cleared by memset instead of its initialiser 892 (2764 B); `available`
// computed before the player loop 878; the adjusted value started from `rating` 885 (2768 B); the averages' zero test on
// the element 855 (2796 B, a behaviour change: retail tests the array's address, not kept).
// M3 lane 8 r217 (h2m fast with 0x73530 (MATCH), 0x192e60, 0x631f0, 0x193300, 0x1932c0, 0x63220, 0x1931a0, 0x66050; control 871).
// Diagnostics in 0x192e60's file, restored: 2, 8 and 24 redundant `result = NULL;` statements in 0x192e60 871 each (the same code
// everywhere: the inline choice does not follow the callee's source length); 0x192e60 as nested ifs with a named element pointer
// 853 (2796 B), but 0x192e60 itself 0 -> 20 and 0x73530 MATCH -> 8. Body unchanged; BLOCKED on the link's inline choice.
// Complete machine-ID capture, with both words before clears, split around clears, second after identity,
// or first after total clear 871/867/916/899. Dword histogram with the same publication forms
// 911/933/946/946. NOT kept: the 867 form gains four and shortens to 2748 bytes. Dword cells
// reserve 0xb0 and regress. The opening variant lookup still expands.
// M3 lane 12 r172 (H2M_FAST with 0x73530 and 0x192e60, both MATCH unless noted; control 871): the output memset ahead
// of the session reads 870 (2796 B; 0x73530 drops to 8); the opening test split in two 871; the opening exit as
// `{ result = false; return result; }` 871; the imbalance excess test returning at once (retail's exit at 0x7ea98) 895
// (2752 B); the type-5 scan's exit as `return false` 871. Still BLOCKED on the link's inline choices.
// M3 lane 5 r231 (fast with 0x73530, control 871): the party histogram as `long histogram[16] = {0}` 911 (2748 B), as
// `long histogram[16]` cleared by memset 936 (2716 B); an `inline` declaration of 0x192e60 in this file 871, of 0x193300
// 871; the capacity compares written callee first 871 (same code each). All restored.
// Machine validity via Boolean AND, logical conjunction, conditional preservation, or an
// independent accumulator 878/858/880/915. With dword cells 915/891/916/954.
// NOT kept: conjunction moves the matched caller's session argument to the stack. The
// independent dword accumulator reaches 0xb4 but shortens the body to 2700 bytes.
// Round 463. Captured group count for group construction only, summary field throughout, summary count
// throughout, or published count throughout 884/901/879/879 with word cells. Dword versions
// 921/929/943/943. Dword cells shrink the frame but shorten the body. The lookup and capacity call
// boundaries still differ.
// Rejection byte 890, declared at entry 890 or after admission 904. Accumulated machine,
// party or capacity rejection 885/895/893. Single exit with rejection byte 874, or with
// result initialized after the clear 903. The frame stays above 0xb4 and the opening
// lookup still inlines.
// M3 lane 16 r177 (h2m fast with 0x73530, 0x192e60 and 0x63220, all MATCH unless said; control 871 at 2780 B): the loop's
// variant lookup as a call to the existing 0x192e60 (the top call still expands) 1013 (2620 B: several capacity and rating
// accessors then stay calls); the machine-id array declared at the function top 871 (same code); the histogram declared
// at the top 874; `available` computed after the averages, ahead of the party masks, 862 (2800 B, but 0x73530 loses its
// match, 8); `adding_group` declared with the party locals 882. Still BLOCKED on the link's inline choice for the top
// 0x192e60 call.
// M3 lane 1 r153 (H2M_FAST with 0x73530 and 0x192e60, both MATCH; control 871): the type-5 exit as `return false` 871;
// the opening test as two early returns (summary, count and variant, then the capacity pair) 871; the rated test on
// `rating` for `adjusted` 875; the loop lookup's validity tests and its 0x1934f0 test as nested ifs 871;
// `adding_group` declared beside `result` 881. Retail re-reads the variant type after each call and threads the loop
// lookup's negative-index branch past the `if (variant_index)` test.
// M3 lane 6 r229 (H2M_FAST with 0x73530 and the callees, control 871): the existing noinline declaration on 0x1934f0
// dropped 871 (0x192e60, 0x1934f0, 0x192db0, 0x66050 and 0x73530 MATCH; the top lookup still expands); `inline` on
// 0x631f0's definition 871 and a `__forceinline` redeclaration of it here 871 (same size: the loop's call stays a call);
// the loop's hand-written 0x1931a0 scan as a call to 0x1931a0 986 (2648 B, 0x73530 148); that with `inline` on
// 0x1931a0's definition 962 (0x63220 55, 0x73530 164). Survey: every matched function that keeps a depth-0 0x192e60 call
// out of line does so under a test (0x73ca0) or inside an existing inline_depth(0) region (0x6dcc0, 0x73530, 0x66050,
// 0x90880), so the top call stays the link's choice.
// M3 lane 1 r158 (h2m fast with 0x73530, 0x63220 and 0x192e60, all MATCH unless noted; control 871; re-measures on today's base,
// which rose from the 766 of the earlier rounds): the single-exit form (the opening test sets `result = false`, the type-5
// scan and the rest in the else arm, the rest under `if (result)`) 903 (2748 B; the call set is unchanged: the top lookup
// still expands and 0x193300 and 0x631f0 stay calls); the loop's variant through 0x192e60 at the loop body's top level 949
// (2700 B: the top lookup still expands, so the loop site no longer takes the one inlined copy); `long histogram[16]` 911
// (2748 B, frame 0xb0: the histogram now shares the machine-ID copy's storage, retail's 0xb4 has four bytes more); the party
// minimum/maximum/spread copies in the matched accessors' result-first form 894 (2728 B), with `long histogram[16]` 942
// (2696 B, frame 0xb0); the result flag and the output clear ahead of the session reads 859 (2796 B) but 0x73530 8 (lost,
// and retail clears the output after the reads).
// m3 lane 4 r251 (H2M_FAST with 0x73530 and 0x192e60, both MATCH; control 871): the party histogram's cells `short` 871;
// `use_parties` computed ahead of the team-count block 875; the rated count stepped ahead of the average sum 871;
// `bool result = true;` after the output clear 871; the player loop's group copy ahead of the identity copy 877 (2784 B).
// M3 lane 15 r139 (h2m fast with 0x73530, 0x71730 (376), 0x6fa60, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x193250,
// 0x1931a0, 0x1931d0 and 0x72330; control 871, aligned 1016): round 81 forms re-measured on this body. Both failure exits
// as `result = false;` joined to the one `return result;` (type-5 scan under `result &&`, the rest under `if (result)`) 988
// (2952 B, aligned 846; 0x73530 8); that with the player value through the existing 0x63220 957 (2920 B, aligned 893);
// that with the file-local ratings accessors replaced by the matched 0x1934d0/0x1933d0/0x1933a0/0x193440/0x193400 and the
// type tests by 0x1934b0/0x193470, 902 (2892 B, aligned 786; 0x73530 8; the top 0x192e60, 0x1931a0 and 0x193250 still
// expand and 0x193300 stays a call). On the early-return body: the player value through 0x63220 1012 (2608 B); with the
// accessors 1103 (2516 B); the accessors alone 917 (2724 B, aligned 785). Body unchanged.
// Guarded opening lookup with lower/upper/full/nested index bounds and word buckets
// 888/888/885/885. The same guards with long buckets 937/937/942/942.
// NOT kept: the guarded call adds a rejection path where retail calls unconditionally.
// Long buckets reduce the frame to 0xb0, short of 0xb4, and all eight scores rise.
// M3 lane 3 r304 (h2m fast with 0x73530, 0x63220 and 0x192e60; control 871, 2780 B, 0x73530 MATCH; body unchanged).
// Reading: the link-time expansions here follow the estimated frequency of each call site, and the estimate is what
// separates retail from ours. Retail's seven calls are the opening 0x192e60, 0x1932c0, 0x1934f0 (inside the lookup
// expanded in the player loop), 0x1931a0 (the maximum's second evaluation; the first is expanded), 0x91e30, 0x193250 and
// 0x91f00. With the player loop written as a call to the existing 0x63220 (declared here): early returns as on main
// 1012 (2608 B: the helper stays a call, because the five-term validity test in front of an early return leaves the
// rest of the function at a thirty-second); without the second early exit (diagnostic) 1087; with no early exit at all
// (diagnostic) 971 (2920 B: the helper and everything in it expand, 0x73530 lost at 8); the validity test clearing the
// result with `if (!result) return result;` after it 977 (2920 B, the same expansions, 0x73530 8), on main's hand-written
// loop 1013 (2952 B); that exit test written two or three times (diagnostic) 948 (2696 B: the helper a call again),
// four times 1028 (2592 B, 0x193250 a call again). So retail's loop sits between one and two halvings. Exit structures in
// that band: the clearing test, then the type-5 scan in its else arm, then one exit test: 964 (2908 B); the clearing
// test, an exit test, the type-5 scan, an exit test outside the scan's block: 964 (2908 B); the scan guarded by the
// result instead 901 with the guard below. In all of them the opening lookup still expands (retail calls it) until it
// sits behind one more two-way test: with the diagnostic `if (result) variant = function_192e60(variant_index);` (always
// true, no code) the two 964 forms give 858 at retail's 2828 B, 0x73530 MATCH, with six of retail's seven calls in place
// (ours still calls 0x193300 where retail expands it and expands 0x193250 where retail calls it); lead patch
// build/r304/lead-7e210-858.patch in the m3-lane3 worktree, not kept: the guard is a test that is always true. Natural
// spellings of the opening on the second 964 form: the result declared ahead of the lookup, or first of all, 945 (2900
// B); the variant declared NULL and then assigned 964; the accessor called in the lookup's argument 951 (2924 B); the
// lookup only when there is a summary 916 on the 977 form (0x73530 1: the call then follows the summary read); the
// 0x5b060 accessor with two returns 966 (and 0x5b060 itself lost, 27 B for 26). None makes the opening lookup a call.
// M3 lane 15 r143 (fast screens with 0x73530, 0x63220, 0x192e60, 0x192db0, 0x193f50 and 0x5b060 listed; control 871 at
// 2780 B, 0x73530 MATCH; body unchanged). Asked whether the three expansion choices that differ (the opening 0x192e60
// and 0x193250 expand here where retail calls them, 0x193300 is called where retail expands it) come from how the
// callees themselves are written, since each goes the other way for a callee of about the same size. They do not. In
// the callees' file: 0x192e60 and its siblings calling the real 0x192db0 and 0x193f50 in place of the file-local
// inline copies of those two (the file's 34 functions, 0x63220 and 0x73530 all MATCH) leaves this function at 871, lane
// 3's guarded lead at 858 (2828 B) and its unguarded form at 945 (0x73530 8), the same code each; 0x193300 with the
// capacity selection written in its own body and 0x193250 returning it at its shared label (no forced-inline copy; all
// 36 MATCH) the same three values; both together the same; 0x193250 returning 0x193300 from each of its two cases
// instead 868 (2848 B) with 0x193250 lost (56 B for 100). So the choices do not follow the callees' spelling, and the
// opening lookup still needs one more two-way test in front of it that emits no code.
// M3 lane GA r1 (fast with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0; control 871 at
// 2780 B, aligned 1016 / masked 616, 0x73530 MATCH; body unchanged). Tested 11 untried combinations of the single-exit /
// 0x63220 / long-histogram / result-first helpers: all 5 file-local helpers in result-first form on base 919 (2724 B,
// aligned 795, masked 399, 0x73530 MATCH); that + `if (!balance_teams_by_count) result = false;` + 3-way add_mask minimum
// 924 (2724 B, aligned 792, masked 399, 0x73530 MATCH); single-exit + 0x63220 + `long histogram[16]` memset 913 (2868 B,
// aligned 887, 0x73530 8); same with `word histogram[16]` 957 (2920 B, 0x73530 8); same + all 5 result-first + balance
// `if` 891 (2868 B, aligned 791, masked 397, 0x73530 8) and with word histogram 897 (0x73530 8); that + excess early
// `{ result = false; return result; }` + 3-way add_mask minimum 935 (2892 B, aligned **788**, masked **390**, 0x73530 8);
// single early return after `else if (type == 5)` + 0x63220 + long histogram 880 (2836 B, aligned 819, 0x73530 8); opening
// `{ result = false; return result; }` + type-5 + `if (result)` + 0x63220 + long histogram 1141 (2480 B, 0x63220 stays a
// call, 0x73530 MATCH); positive nested 5-term `&&` admission + 0x63220 + long histogram 1157 (2464 B, 0x63220 a call,
// 0x73530 MATCH); single-exit + 0x63220 + long histogram with summary read before variant_index/variant 914 (0x73530 8).
// Confirms every form that inlines both the opening 0x192e60 and 0x63220 spills session off EAX and breaks 0x73530 (8).
// Round 469: cached machine-scan count with conditional false store/Boolean AND/logical
// update 871/878/858. Pointer range with the same updates 883/879/863. Cursor advanced
// at the comparison with conditional false store or Boolean AND 883/880. NOT kept: 858
// loses 0x73530. The 863 range and repeated result stores differ from retail's countdown
// and conditional false store. Frame 0xd0 versus 0xb4 and lookup expansion remain.
// M3 lane 16 r187 (h2m fast with 0x73530, 0x63220 and 0x192e60; control 871 at 2780 B; lane 3 r304's guarded lead rebuilt
// 858 at 2828 B; body unchanged). Every matched caller of 0x192e60 on main (0x73530, 0x741f0, 0x90880 and the others)
// keeps its top-level lookup out of line only inside an inline-depth 0 region, so retail never expands the lookup at
// an entry-level site and expands it only inside the hotter player loop; this build expands it at every site that
// runs once. On the lead's exit structure (the chain clearing the result, one exit test after it, one after the type-5
// scan, the loop through 0x63220): the plain opening 945 (2900 B, 0x73530 8, re-measured); the index computed by a
// written-out `live ? value49c8 : NONE` 947; as a NONE default overridden under the liveness test (0x73530's own
// spelling) 945; the lookup written in both arms of the liveness test (`if (live) { index = value49c8; variant =
// lookup(index); } else { index = NONE; variant = lookup(index); }`) 850 at retail's 2828 B with 0x73530 MATCH: each
// arm's call then runs at half the entry's rate, neither is expanded and the two calls merge back into retail's single
// call after the join. Not kept: two arms that differ only in the index are a steering form (patch
// build/r187/lead-7e210-850-two-arm.patch in the m3-lane16 worktree). Callee side, with the plain opening: 0x1934f0
// declared without its noinline 945 (same code everywhere); 0x192e60 with two returns 1043 (0x192e60 itself 60 B for
// 68, 0x63220 150 B for 94); 0x192e60 with the validity chain written in its own body 945 (0x192e60 14).
// M3 lane GB r2 (13 trials, fast control 871 at 2780 B, aligned 1306 / masked 1026, 0x73530 and 7 callees MATCH throughout; body restored):
// Result-first switch helpers (0x193440/0x193400 shape) 905 (2752 B, aligned 1159); all 5 result-first helpers + ratings_party_limited(variant) in add_mask + 3-way add minimum 899 (2744 B, aligned 1141, masked 917); 3-way add minimum + ratings_party_limited alone 872 (2784 B); inverted add_mask branches 872 (2784 B); switch add_mask 894 (2748 B); merged team-type if 908 (2752 B); merged team if + if (!balance_teams_by_count) result = false 910 (2748 B); adding_group before out->maximum + ternary first = first == NONE ? count : first 877 (2780 B); single rating read + pre-loaded group first_rating 890 (2764 B); { result = false; return result; } at opening and excess exits + if (!balance) 917 (2732 B); local group_mask accumulator + early adding_group 888 (2768 B); combined retail-shaped lower half 885 (2724 B, aligned 1129, masked 935); combined + scoped machine_ids + memset long histogram[16] 955 (2676 B, aligned 1109, masked 916). All retail-shaped lower-half forms cut aligned/masked diffs while shortening the already-short body (top 0x192e60 still expands and 0x193300/0x631f0 stay calls).
// GB9 (fast with 0x73530, 0x91f00 (34 throughout), 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0, 0x91e30; control 871 at 2780/2828 B, aligned 1205, masked 1024; 11 trials, all 0x73530 MATCH, body unchanged):
// 5-case switch helper for add_mask minimum 858 (2804 B, aligned 1213, masked 1032: gains only from an extra 20-byte jump table retail does not emit; not kept); add_mask maximum via ratings_party_limited + matched 0x1933d0 877 (2780 B); matched bool predicates 0x193470/0x1934b0/0x1934d0 only 884 (2780 B, masked 978); matched switch accessors 0x193440/0x193400 only 905 (2752 B); matched party bounds 0x1933d0/0x1933a0 only 897 (2744 B, aligned 1114); negated add_mask ifs 871 (same code); `!function_193490(variant)` for add_mask 883 (2764 B); party `first` ternary alone 871 (same code); type-5 scan without early return (`if (result)` around rest) 894 (2764 B); two-stage single-exit admission keeping 0x631f0 903 (2748 B); combined 5-case add minimum + matched predicates + 0x1933d0 max 857 (2816 B, masked 996, same extra jump table; not kept). Opening 0x192e60 expansion and out-of-line 0x193300/0x631f0 remain; body stays at 871.
// The output pointer is loaded early and the opening variant lookup still expands. Using the clear result
// in the player, group, both participant, or party phases scores 872/902/891/926 with word cells and
// 905/925/917/954 with dword cells. Player, group and combined participant dword forms reach the 0xb4 frame
// but shorten the body. Player and combined forms change the matched caller.
// Initialize the first party's span or both endpoints 893/893, extend only
// an existing span 871, first-party count on either side of its update 933/895,
// conditional span 911, initialize from the last-party sentinel 890/910.
// NOT kept: all tie or regress and leave the opening call and frame different.
// M3 lane GA r6 (19 source trials + 1 diagnostic, fast with 0x73530/0x63220/0x192e60/0x193300/0x1932c0/0x1931a0/0x193250/0x631f0/0x1934f0, control 871 at 2780 B, 0x73530 MATCH; body unchanged): single-exit + 0x63220 + long/word histogram 906/957 (0x73530 8); with else-if type-5 or positive if 844/844 (2852 B, frame 0xb4, 0x73530 8); + all 7 matched 0x1933a0..0x1934d0 accessors + if-balance + excess early return 977 (aligned 540, 0x73530 8), + memset/scoped/cmove 969 (aligned 538, 0x73530 8), + result-first spread + switch minimum + excess clear (`else if` type-5) 833 (2896 B, aligned 458, masked 412, frame 0xb4, tail-duplicated false epilogues, 0x73530 8); diagnostic inline_depth(1) 957 (0x73530 8); single-exit on main's hand-written loop 988 (0x73530 8, proving single-exit alone loses session-in-EAX while top 0x192e60 expands). Early-return forms keeping 0x73530 MATCH: if-balance alone 905; result-first spread + switch minimum + if-balance 897; all 7 matched accessors + if-balance + excess clear/return 893/891 (masked 427/453), + scoped long histogram memset 932/940 (masked 402/426, frame 0xb0); opening return-false + type-5 `if (result)` with hand-written loop 893, with 0x63220 + real accessors 1040 (2580 B, masked 337, 0x63220 stays a call), with 0x63220 on main accessors 1002; early-return + 0x63220 + real accessors 1053; main base + scoped long histogram memset 936.
// M3 lane 16 r190 (fast screen with 0x73530, 0x63220 and 0x192e60, all MATCH unless said; control 871 at 2780 B, aligned
// 1020; body unchanged). Diagnostic, a one-object link of this file with the callees' objects at other inline thresholds
// (the build's is 81): on main's body the opening lookup is a call from 37 to 46 and expands from 50 (and below 35,
// where its nested validity test is left a call), the bottom 0x193250 expands from 63-65, the capacity switch 0x193300
// from 83-84, 0x1932c0 from 121-160 and 0x631f0 from 161-240, so no single threshold gives retail's set on this body
// (retail calls the lookup and 0x193250 and expands 0x193300 and 0x631f0). The same link without the build's size
// ballast keeps the loop's 0x63220 a call at 81 on the result-clearing exit forms, where the ballasted link expands
// it as the full build does: the choices follow the program's size as well as each site's cost, which fits retail
// cutting sites by priority under a growth budget rather than at a flat threshold. Forms: the accessor called in the
// lookup's argument with the index read again after it 861 (2800 B, aligned 1030: a second read placed after the
// call, not kept); the opening test as a three-way chain clearing the result (the null tests, the capacity pair, the
// type-5 scan in the last arm) with one exit test 951 (2924 B, aligned 794, 0x73530 8), with each capacity bound its
// own arm 951 (same code); the two capacity bounds named after the null tests' early return 883 (2784 B); the opening
// and the excess exits both as `{ result = false; return result; }` 895 (2752 B). Still BLOCKED on the link's inline
// choice for the opening 0x192e60 call.
// M3 lane GA r10 (fast with 0x73530/0x63220/0x192e60/0x193300/0x1932c0/0x193250/0x631f0 ALL MATCH in every run; control 871 at 2780/2828 B, al 1304, mk 1024; 15 source trials + 2 flag diagnostics; body unchanged). Flag diagnostics: `/O2 /Gr` 875 and `/O2 /Ob1 /Gr` 875 (2780 B, frame 0xd0, top 0x192e60 still expands). Source trials keeping 0x73530 MATCH: player loop calling `function_192e60(variant_index)` on 871 base 1013 (2620 B, fr 0xd4), + scoped `long histogram[16]` `for` loops 1037 (2588 B, fr 0xb4, +0x8), + `SUMMARY_MAX` (`function_1931a0`) 1033 (2588 B); positive single-exit admission (`if (summary && ...) { ... } else result = false;`) keeping 0x631f0 903 (2748 B, fr 0xd0), + scoped `long histogram[16]` `for` loops 984 (2644 B, fr 0xb4, +0x8); split summary/variant admission 871 (same code); opening session reads written inline (no `get_value_49c8`/`get_data_4a00`/max calls) 871 (same code), + 0x63220 call 1012 (2608 B, fr 0xc4); scoped `long histogram[16]` `for` loops alone 978 (2656 B, fr 0xb4, +0x8, al 1050); tail predicates via all 7 matched 0x1933a0..0x1934d0 accessors + `if (!balance)` + 3-way minimum 877 (2788 B, mk 751), + all accessors in histogram/group loops with word histogram 892 (2760 B, mk 673), + scoped `long histogram[16]` `for` loops 917 (2724 B, fr 0xb0, mk 642), + positive admission 933 (2700 B, fr 0xb0, mk 647), + excess early return 907 (2728 B, fr 0xb0, mk 656), + loop `function_192e60` and `function_1931a0` max 1032 (2588 B, fr 0xb4, +0x8, al **732**, mk **599**). All 15 forms keep 0x73530 MATCH and cut aligned/masked diffs sharply, but LTCG still inlines top 0x192e60 and keeps 0x193300/0x631f0/loop-0x192e60 out of line, leaving the body short of retail's 2828 B.
// M3 lane 16 r191 (h2m fast with 0x73530, 0x63220 and 0x192e60, all MATCH; control 871 at 2780 B, aligned 1016,
// masked 415; body unchanged). Retail's player loop expands the lookup (index tests, `imul 0x614`, the 0x1934f0 call)
// and calls 0x1931a0 once; the loop's `while` over field_51c is 0x1931a0's body. Forms: the loop through the existing
// lookup 1013 (2620 B, re-measured as GA r10: it merges with the opening lookup); the loop's validity test through the
// existing 0x192db0 923 (2732 B); the lower bound and the adjustment both through 0x1931a0 in one test 1000 (2652 B), as a
// named lower bound 986 (2648 B: the two calls merge); the add-mask arm's inner `type == 3 || type == 4` written as the
// `type == 4` it reduces to there 878 (2764 B). Still BLOCKED on the opening lookup's inline choice.
// M3 lane 4 r264 (h2m fast with 0x73530, MATCH each run; control 871; body unchanged): retail's party histogram is 16
// dwords at +0x44, the same cells as the machine id copies (both cleared with `rep stosd`). Forms: the opening test as
// five separate early returns 908 (2752 B); as two early returns (summary tests, then variant tests) 871 (same code);
// the machine scan's exit as `return false;` 871 (same code); the machine id copies in a block of their own around the
// group loop 871 (same code, frame unchanged); both party scans as plain index loops 940 (2716 B), the first one only
// 923 (2716 B).
// M3 lane 15 r152 (h2m fast with 0x73530, 0x63220 and 0x192e60, all MATCH; control 871): forms first listed on the 766
// base, re-measured on today's 871: the group clears chained (`averages = rated_counts = total_counts = 0`) 871; the
// three NONE extrema stores chained 871; those two with the no-rated reset chained too 871; the machine id copy as a
// 12-byte memcpy 871; the machine id array declared at the top of the body 871 (same code each). Body unchanged; still
// BLOCKED on the link's inline choice for the opening 0x192e60 call.
// M3 lane 11 r176 (fast screen with 0x73530; control 871): the opening test's capacity pair in the other order 871 and
// with `!variant` tested first 871 (same code each); the player loop bounded by the summary's player count 883
// (0x73530 8); the group loop bounded by the summary's machine count 878; the output clear ahead of the capacity
// read 854 (2796 B, 0x73530 8: not kept). Body unchanged; still BLOCKED on the link's inline choice for the opening
// 0x192e60 call.
// M3 lane GA r28 (16 fast trials with 0x73530/0x63220/0x192e60/0x193300/0x1932c0/0x1931a0/0x193250/0x631f0/0x91e30 all
// MATCH, 0x91f00 34 throughout; control 871 at 2780/2828 B, fr 0xd0, al 1304, mk 1024): cache two-use `spread_limit`
// 982 (2656 B, fr 0xd4); cache two-use `allowed` imbalance 975 (2648 B, fr 0xd4); `add_mask` minimum via 3-way `if`
// (`type > 3 ? (type == 4 ? field_5fc : height) : 1`, no jump table) 872 (2784 B); `add_mask` maximum via
// `ratings_party_limited` 871 (same code); switch helpers result-first without `__assume(0)` 956 (2665 B, 803/798
// insns); excess early `{ result = false; return result; }` 895 (2752 B, al 1170); `rated_count > 0` first 871;
// `total_counts[i]++` before rated check 871; positive admission with `else { result = false; return result; }` 871;
// excess `if` without ternary 872; team-type checks in 3/4/5 order 880; merged team blocks 908 (2752 B, mk 997);
// combined retail lower half (no-assume switch + 3-way min + `ratings_party_limited` max + `if (!balance)` + excess
// return) 965 (2644 B), + result-first party min/max/spread 983 (2639 B, al 829, mk 926), + scoped `machine_ids` and
// `long histogram[16]` memset 1027 (2591 B, fr 0xb0, al 822, mk 888); `summary->machine_count` group loop 900. Body
// unchanged at 871; still BLOCKED on the link-wide inlining split (`0x192e60` vs `0x193300`/`0x631f0`).
// M3 lane GA r33 (16 valid fast trials + 1 diag with 0x73530/0x63220/0x192e60/0x193300/0x1932c0/0x1931a0/0x193250/0x631f0/0x91e30
// all MATCH unless noted, 0x91f00 34; control 871 at 2780/2828 B, fr 0xd0; body unchanged): all 5 other register-arg orders on
// `balance_teams_can_add` (0x91f00) 871 each (0x91f00 34/35: its body keeps player_count/extra_count in EDX/EAX); `if` min/max
// in player loop 900 (2764 B); pre-read `group_rating` in group loop 906 (2752 B, fr 0xd4); 5-arm `else if` opening clearing
// `result` + `if (!result) return result;` 1013 (2952 B, 0x73530 8); single-exit `goto done` on opening/type-5/excess 903
// (2748 B, 0x73530 MATCH), + real 0x63220 call 1028 (2592 B, fr 0xc4, 0x73530 MATCH); split summary/variant then capacity
// returns 871 (same code); 3-stage `result = false; return result;` opening 871 (same code); summary/variant return then
// capacity `result = false; if (!result) return result;` 871; `if (summary) { ... } else return false;` 871; `spread = count -
// first` 871; `available` after `out->player_count` 943 (2700 B, 0x73530 8); diag `#pragma inline_depth(2)` 871. Still BLOCKED
// on the link-wide inlining split.
// M3 lane 1 r179 (h2m fast with 0x73530, 0x63220, 0x192e60, 0x193300 and 0x1932c0, all MATCH; control 871): retail calls
// 0x192e60 at the top and expands 0x193300's capacity switch (jump table) where this build does the reverse. Forms: the
// player loop's lookup through the existing 0x192e60 in place of its written-out tests 1013 (2620 B); `result` declared
// first 871; the capacity tests written `function_193300(variant) < capacity || function_1932c0(variant) > capacity` 871;
// the machine id array declared ahead of the group count store 871 (all three the same code); the party spread computed
// once after the party scan (`last - first`, NONE - NONE = 0 when none qualify) 907 (2748 B). Body unchanged.
// M3 lane 3 r322 (fast screen with 0x73530, MATCH each time; control 871; body unchanged; still BLOCKED on the link-wide
// inlining split): the first group-size histogram fill as a plain indexed loop 923 (2716 B); the two team-type tests
// as one block 908 (2752 B); the allowed imbalance read once into a local 975 (2648 B: retail calls it twice); the
// machine id array declared before the player loop 871 (same code); the group test through the summary's group
// array 931 (2716 B).
// M3 lane 4 r274 (fast screen with 0x73530, 0x63220, 0x192e60, 0x193300 and 0x1932c0; control 871): `available`
// computed ahead of the type-5 scan 866 (2784 B, 0x73530 8); `adding_group` declared beside `result` at the top 881;
// the histogram declared bare and cleared by memset 892 (2764 B); teams and team size in one declaration 871 (same
// code); the first two together 874 (2796 B, 0x73530 8). Body unchanged; still the link's inline split.
// M3 lane 11 r183 (h2m fast with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250 and 0x631f0, all
// MATCH; control 871 at 2780 B, aligned 1016, masked 415). Local shapes read from retail's lower half, each measured
// alone: the party histogram as 16 longs (retail clears and increments dwords) 911 (2748 B, aligned 997, masked 379),
// declared bare and cleared by memset 936 (2716 B); the balance result as `if (!balance(...)) result = false;` (retail
// tests AL and stores it to the result byte) 905 (2752 B); both 932 (2720 B, aligned 990); a pointer to the output's
// imbalance used for the call, the zero store and the excess test (retail keeps that address in ESI) 904 (2764 B,
// aligned 1074); all three 898 (2764 B). Each shortens the body further from retail's 2828 B while the opening stays
// displaced, so the score rises. Still BLOCKED on the link's inline choice for the opening 0x192e60 call. Body
// unchanged.
// M3 lane 4 r279 (fast screen with 0x73530, 0x63220, 0x192e60, 0x193300 and 0x1932c0; control 871): the output clear
// first, ahead of the variant lookup, 870 (2796 B, 0x73530 8); the capacity read first 873 (2784 B, 0x73530 8); the
// summary read first 860 (2796 B, 0x73530 8); the type-5 machine scan ending in `break` 887 (2768 B); `result`
// declared between the summary and the capacity read 871 (same code). Body unchanged; still the link's inline split.
// Admission over the acquired inputs scored 1013, the capacity interval 886, the complete machine-user scan 990
// and both admission phases together 933. Returning session inputs together scored 1047, clearing the output
// during admission 959, calculating admitted ratings separately 3279 and returning the validated variant 973.
// Admission and separate calculation with the existing player-rating call scored 977/3279. Only the capacity
// interval preserved the caller, with the frame still at 0xd0.
// M3 lane GA r46 (22 untried fast trials across 2 batches with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0,
// 0x1931a0, 0x193250, 0x631f0 and 0x91e30 all MATCH unless noted, 0x91f00 34; control 871 at 2780/2828 B, fr 0xd0;
// body unchanged): reducing branch depth ahead of 0x193300 via 2-term `result = summary && count <= capacity` (or
// `if (!summary || count > capacity) result = false;` or 2-term `bool has_summary`) followed by `if (!result ||
// !variant || cap > 0x193300 || cap < 0x1932c0)` naturally inlines 0x193300 alone (exact 7 jump tables, 0x1932c0
// and 0x193250 kept calls) at 865 (2836 B, fr 0xd0), NOT kept: moves session onto stack and breaks matched 0x73530
// (score 8) while top 0x192e60 still expands; 3-term `bool valid` / `result` 1072/1095 (3004/3020 B, 10 jump tables:
// inlines 0x193300, 0x1932c0 and 0x193250, 0x73530 8); 4-term `result` 1020 (2968 B, 0x73530 8); 5-term `result` +
// `if (!result) return result;` 1013 (init after memset 1013, + 0x63220 977; single-exit `if (result)` 1024, +
// 0x63220 978; 2-arm `else if` result clear 1013, + 0x63220 977; all 0x73530 8). Keeping 0x73530 MATCH: 3-term
// early return + positive 2-term cap `if`/`else` 871 (+ 0x63220 1012), nested positive `if` with early returns 871,
// 4-term + separate min return 871, 3 separate returns + cap pair 871, named `max_cap` after 3-term return 871,
// positive 5-term `&&` with `else { result = false; return result; }` 871 (all same code); nested 3+2 single-exit
// 886 (2768 B); matched 0x193470/0x1934b0 predicates in team/add_mask arms 875 (2792 B). Still BLOCKED on top
// 0x192e60 link-wide expansion.
// M3 lane GA r49 (11 untried fast trials on faithful 11-VA fast list, control 871 at 2780/2828 B, fr 0xd0, jt 6, al 792,
// mk 508, all 9 matched companions MATCH throughout; body unchanged): `adding_group = false` placed between `out->average
// = NONE` and `out->player_count` 877 (2780 B); scoped `machine_ids` + `word histogram[16]` memset 892 (2764 B, fr 0xd0);
// scoped `machine_ids` + `long histogram[16] = {0}` keeping countdown loops 911 (2748 B, fr 0xb0, al 754, mk 469);
// `long adjusted = rating` 885 (2768 B, al 764); `out->first[i]` read back for `adjusted`/`rating` 886 (2768 B); excess
// literal `return false` 895 (2752 B, al 788, mk 503), with `if` instead of ternary 893 (2752 B); combined scoped long
// histogram + `adding_group` pos + `adjusted = rating` 915 (2732 B, fr 0xb0, al 722, mk 482); group inner `continue`,
// 3-term + two separate capacity returns, and `add_mask` `count > available` `continue` all 871 (same code). Still
// BLOCKED on the link-wide inlining split (`0x192e60` expanded at entry while `0x193300` and `0x631f0` stay calls).
// M3 lane 11 r192 (fast screen with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0,
// 0x91e30 and 0x91f00; control 871, aligned 1016, masked 415; companions unchanged): the opening lookup given the
// session accessor directly 875 (2796 B); the excess as `excess = 0; if (...) excess = ...;` 872; the two party limit
// tests as one `||` condition 902 (2764 B); the group and add masks cleared in one chained assignment 871; the
// minimum count as `minimum = 1; if (type == 4) minimum = ...;` 871 (the 871s the same code). Body unchanged.
// M3 lane 1 r192 (fast screen with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0, 0x91e30
// and 0x91f00; control 871, masked 527): one test around the top lookup keeps it a call as retail does: `if
// (variant_index != NONE)` (match-only, the callee makes the same test) 888 at 2732 B (masked 485; 0x193300 still a
// call). The loop's lookup with the range test as an outer `if` 871 (same code); through a `valid` bool set by the
// validity call 877; the player's group named for its copy and the highest-value query 877; the type-5 scan through a
// walked pointer 871 (same code); the rated minimum and maximum as two `if` statements 900 (2764 B). Body unchanged.
// M3 lane 7 r257 (h2m fast with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0 and
// 0x91e30, all MATCH unless noted; control 871, aligned 1016): `result` declared ahead of the session reads 871 (same
// code); the capacity read ahead of the summary 867 (2800 B; 0x73530 MATCH -> 8); the rated-count test with its arms
// swapped 871 (same code); the validity test with `!variant` first 871 (same code); the type-5 scan's memcmp with the
// constant first 871 (same code); re-measured the summary read ahead of the lookup 858 (2796 B; 0x73530 -> 8). The top
// lookup sits after the accessor's join at the lowest site frequency, so its expansion is the link's calibration. Body
// unchanged.
// M3 lane GA r57 (13 untried fast trials + 1 re-measure with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0,
// 0x193250, 0x631f0 and 0x91e30 all MATCH, 0x91f00 34 throughout; control 871 at 2780/2828 B, fr 0xd0, al 1211, mk 508;
// body unchanged): 2+3 early-return split 871, with `result = false; return result;` 871, 1+1+3 early-return split 871,
// nested positive 2+3 split 871 (all same code: unlike GA r46's 2-term result-flag split, early-return splits keep
// 0x193300 a call and 0x73530 MATCH); `add_mask` minimum via 2-case switch (`case 4`/`case 5`/`default: 1`) 873 (2784 B)
// and via if/else-if/else 871; extrema stores in struct order 871; two-use `dst_id` pointer in player loop 896 (2768 B);
// swapped min/max ternaries 871; group inner `continue` 871; `rated_count <= 0` 871; cached party min/max in eligible
// scan 927 (2732 B, fr 0xd4, al 1029, mk 470); re-measured cached `allowed` imbalance 975 (2648 B, fr 0xd4); combo 2+3
// split + 2-case switch min + `memcmp == 0` 873 (2784 B). Still BLOCKED on the link-wide inlining split (`0x192e60` vs
// `0x193300`/`0x631f0`).
// M3 lane GA r59 (20 untried fast trials across 2 batches with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0,
// 0x1931a0, 0x193250, 0x631f0 and 0x91e30 all MATCH, 0x91f00 34 throughout; control 871 at 2780/2828 B, fr 0xd0, al
// 1211, mk 508; body unchanged): `add_mask` minimum via `type <= 3 ? 1 : (type == 4 ? field_5fc : height)` ternary or
// if/else-if/else 872 each (2784 B; + early return before `add_mask` + nested `count <= available` 872); `use_parties`
// in `2 || 4 || 5` order 879 (al 1208, mk 505); team type checks in `5 || 4 || 3` order 871 (mk 610); group identity
// copy ahead of zeroing 896 (2764 B); positive `if (out->rated_counts)` branch order 871 (mk 513); pointer-end loops
// for both histogram/party scans 941 (2704 B, fr 0xd4, al 1076, mk 483); indexed loop for the second party scan only
// 952 (2700 B, fr 0xd4, al 1047, mk 475); swapped `group_mask` spread tests 871 (2796 B, al 1173); cached tail `long
// type = variant->type` 877 (al 1128, mk 502); `average`/`rated_count` ahead of min/max 871 (mk 520); player loop
// stores in struct order (`first`, `second`, `groups`) 893 (2764 B); `rated_counts[i]++` ahead of `averages[i] +=`
// 871 (mk 510); full 5-case `switch (variant->type)` for `add_mask` 880 (2780 B, al 1185, mk 555); early return before
// `add_mask`, outer `rating_variant`, `memcpy` for player/group identities, `type == 5 && machine_count > 0`, and
// `add_mask` `while` loop all 871 (same code). Still BLOCKED on the link-wide inlining split (`0x192e60` vs
// `0x193300`/`0x631f0`).
// r261 (5 trials, fast with 0x73530/0x63220/0x192e60/0x193300/0x1932c0/0x1931a0/0x193250/0x631f0/0x91e30, control
// 871 at 2780 B): the two team-type tests through one named `team_game` bool 899 (2748 B); the three NONE stores
// before the extrema as one chained assignment 871 (same code); `ratings_party_limited(variant)` named once for the
// party scan and the group-mask test 892 (2772 B); the group/add mask clears moved ahead of the party scan 948 (2716 B,
// 0x73530 8); the NONE stores and rated-count clear that the opening memset already covers dropped 883 (2768 B).
// Body unchanged; the inline split above stays the cause.
// M3 lane 14 r192 (fast with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0 and 0x91e30; control
// 871; body unchanged): the opening test setting `result = false` with the type-5 scan as its `else if` and the rest under `if
// (result)` 963 (2936 B; 0x73530 MATCH -> 8); the scan under `result &&` 988 (2952 B); the rest (the scan keeping its early
// return) in the opening test's `else` 886 (2768 B); the first form with the player value through 0x63220 933 (2920 B), the
// third so 1012 (2608 B).
// M3 lane 4 r302 (fast screen with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0 and
// 0x91e30, all MATCH; control 871). Site-frequency probes of the opening lookup: the state test written out with the
// lookup in each arm (the value's arm calling 0x192e60, the NONE arm calling it with NONE) 902 (2720 B: the value arm's
// call stays out of line at its lower frequency and the NONE arm folds to NULL); that with the player loop's lookup
// through 0x192e60 1034 (2588 B); the NONE arm setting the variant NULL with no second call 974 (2656 B), with the loop's
// lookup through 0x192e60 1023 (2588 B); the loop's lookup through 0x192e60 with the opening exit as `result = false;`
// and the rest in its else arm 1016 (2620 B). The link keeps the call out of line only below the entry's frequency
// and the loop's sites stay colder than the entry, so retail's choice (top called, loop expanded) is still not reached.
// Body unchanged.
// M3 lane 12 r227 (fast screen with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0 and
// 0x91e30, all MATCH throughout, 0x91f00 34; control 871 at 2780 B, aligned 1016, register-masked 415; body unchanged).
// Retail reads the member's rating in the group loop ahead of the rated test (0x7e5e0, between the test and its
// branch) and lays the balance call's arm ahead of the imbalance clear (0x7e9eb-0x7ea30). Tried: the group loop's
// rating read into a local ahead of the rated test 906 (2752 B, aligned 989, masked 416); the imbalance arms
// inverted (`if (type != 5 && type != 3 && type != 4) imbalance = 0; else { call }`) 871 (same code); the imbalance
// cleared ahead of the team test with no else arm 904 (2764 B, masked 637); the inverted arms with the balance result
// as `if (!balance) result = false;` 905 (2752 B, masked 413); the early clear with that 906 (2764 B, masked 640); the
// group rating local with the inverted arms and that 934 (2736 B, masked 415). Each retail-shaped piece shortens the
// body further below retail's 2828 B and raises the positional count, as in the rounds above. Still BLOCKED on the
// link's inline choices (the opening 0x192e60 expanded, 0x193300 a call, 0x193250 expanded).
// Rating floor with a bounded descending index or a full byte cursor 886/872. Bounded forward index,
// backward first-hit call, backward byte range, one gated accessor, positive-only descent or forward byte range
// 855/859/856/988/884/860. Full backward first-hit cursor, separate nonpositive exit, suffix count or pointer
// span 860/861/885/860. NOT kept: retail compares the player rating after a complete index scan. The 855
// form also costs the matched caller eight differences. The two full-range 860s grow the frame to 0xd4/0xd8.
// M3 lane 12 r228 (reduced-image screens with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0
// and 0x91e30, all MATCH throughout, 0x91f00 34; control 871 at 2780 B, aligned 1016; body unchanged). New forms: one
// `if (!adding_group)` around the excess test and the add-mask block 899 (2752 B); the excess as a difference clamped
// at zero (`excess = imbalance - allowed; if (excess < 0) excess = 0;`) 992 (2636 B); the team counts under a
// `switch` on the type (cases 3, 4, 5) 886 (2768 B); the party size test as two nested tests 871 (same code); the
// team counts as conditional initialisers (`teams = <type test> ? teams : NONE; team_size = teams != NONE ? capacity
// / teams : NONE;`) 866 (2796 B, aligned 980); both initialisers on the type test 857 (2800 B, aligned 979); the first
// with the balance block under `teams != NONE` 891 (2764 B); the counts set in an if/else with NONE in the else arm
// 881. Not kept, 857 included: retail's rows there are this body's statements (`or eax, -1`, both NONE stores ahead
// of the three type compares, both results stored after the divide at 0x7e957), and the initialiser forms repeat the
// type test and store 0xffffffff immediates, so their gain is the 20 bytes they add ahead of the lower half, not
// retail's code. Still BLOCKED on the link's inline choices (the opening 0x192e60, 0x193300, 0x193250).
// M3 lane GA r65 (13 untried fast trials with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250,
// 0x631f0 and 0x91e30 MATCH unless noted, 0x91f00 34; control 871 at 2780/2828 B, fr 0xd0, jt 6; body unchanged):
// variant-first opening check (`!variant || cap > 193300 || cap < 1932c0 || !summary || ...`) 933 (2888 B, jt 8:
// inlines both 0x193300 and 0x1932c0, 0x73530 8); 3-term guard + both `max_cap`/`min_cap` named unconditionally 883
// (2784 B); 3+2 split with `{ result = false; return result; }` on both 871 and with `return false;` 871 (same code);
// `variant->type` cached in `add_mask` only 877, in team blocks only 871 (same code); `group_count = out->group_count`
// for both histogram loops 871 (word histogram) / 936 (long histogram + memset, fr 0xb0); `player_count =
// summary->player_count` for `available`/`out->player_count`/player loop 868 (2748 B, mk 917 -> 775, 0x73530 8; same
// with `group_count` 868, 0x73530 8); per-iteration `min_p`/`max_p` in party scan 913; `total_counts[i]++` first with
// cached `out->player_count` in group inner loop 950 (fr 0xd4); in-place `out->adjusted[i]` 900. Still BLOCKED on the
// link-wide inlining split (`0x192e60` expanded at entry while `0x193300` and `0x631f0` stay calls).
// M3 lane 12 r229 (reduced-image screens with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250,
// 0x631f0 and 0x91e30, all MATCH unless noted; control 871 at 2780 B, aligned 1016; body unchanged): the NONE stores
// ahead of `available` 943 (2700 B, aligned 967); `result` declared ahead of the opening lookup 871 (same code); the
// output memset between the summary read and the capacity read 854 (2796 B, aligned 1035; 0x73530 drops to 8, and
// retail reads the capacity first, so not kept); the type-5 scan's increment as `++i` 871 and its compare as `== 0` 871
// (same code each); re-measured: the type-5 exit as `return false` 871 and `long adjusted = rating` 885. Still BLOCKED
// on the link's inline choices (the opening 0x192e60 expanded, 0x193300 a call, 0x193250 expanded).
// M3 lane GD r6 (16 untried fast trials across 2 batches with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0,
// 0x193250, 0x631f0 and 0x91e30, all MATCH unless noted; control 871 at 2780/2828 B, fr 0xd0; body unchanged): on the
// current session-in-EAX base, single-exit positive opening guard 903 (2748 B, fr 0xd0), + real 0x63220 1028 (2592 B,
// fr 0xc4), + real 0x1934xx/0x1933xx accessors + long histogram 1153 (2468 B, fr 0xa8), + retail 3-case add-loop minimum
// (`type <= 3 ? 1 : type == 4 ? field_5fc : height`, matching 0x7eaea's `cmp edx, 3; ... [ebp+0x5f0]`) 1137; single-exit +
// scoped machine_ids + long histogram + retail minimum 927 (2716 B, fr 0xb0); on HEAD: retail 3-case minimum alone 872
// (2784 B), immediate `{ result = false; return result; }` on excess (0x7ea98) 895 (2752 B), real accessors + retail
// minimum 904 (2740 B), result-local party helpers + long histogram + retail minimum 949 (fr 0xb0) / single-exit + 0x63220
// 1054 (fr 0xa4). Split single-exit forms with 0x63220 + real accessors + long histogram + retail minimum: `else if` split
// 1137 (fr 0xa8, 0x63220 still a call); `if (result && type == 5)` + `if (result)` (`t09`) and direct `bool result = ...;`
// (`b2_t3`) both inline 0x63220 with all nested callees and all 7 matched accessors and hit retail's exact frame 0xb4 at
// 912 (2892 B, +0x7, 0x73530 8; raw player loop 945; two separate `if`s 1039 at 2980 B, fr 0xb4, 0x73530 8; one early
// return + `if (result)` 1121, 0x73530 MATCH). Still BLOCKED on the link-wide inlining split.
// M3 lane 6 r291 (fast screen with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0 and
// 0x91e30, all MATCH throughout, 0x91f00 34; control 871 at 2780 B, aligned 1016, masked 415; body unchanged): the
// machine ids declared at the top 871 (same code); the team counts declared at the top 871 (same code); the word
// histogram with its initialiser at the top 904 (2768 B, aligned 883, masked 398: its first clear moves ahead of the
// opening lookup); both arrays at the top 904 (the same); adding_group declared beside the result 881. Still BLOCKED on
// the link's inline choices (the opening 0x192e60 expanded, 0x193300 and 0x631f0 calls; retail the reverse).
// M3 lane GC r9 (16 untried fast trials across 2 batches with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0,
// 0x193250, 0x631f0 and 0x91e30 MATCH unless noted, 0x91f00 34; control 871 at 2780/2828 B, +0x2, fr=0xd0, al=618,
// mk=267; body unchanged): `if (out->rated_count > 0)` branch order 871 (`al=619, mk=272`); `if` min/max in player loop
// 900 (`2764 B`); group inner `if (groups[j] != i) continue` + pre-inc 871 (same code); `party_limited` cached at all 4
// call sites 1004 (`2636 B, fr=0xd4`); `spread = last - first` computed after party loop 897 (`2764 B`); `group_mask`
// bounds cached 933 (`2716 B, fr=0xd4, al=576, mk=258`); combined rated/minmax/spread/gmask 950 (`2700 B`); `add_mask`
// bounds cached + 3-way minimum 934 (`2708 B, al=600, mk=262`); 2-return split with late `result` 885; `group_mask` local
// accumulator with `else` zeroing 882 (`2784 B, al=594`); group loop scalar accumulators + late `machine_ids` store 872
// (`2796 B`); `allowed` local without ternary `excess` 992 (`2636 B, al=574, mk=233`); `available` ahead of `type == 5`
// 866 (`2784 B`, breaks `0x73530`); `type == 5 && machine_count > 0` with `return false` 871; `if (out->player_count > 0)`
// around 0/127/0 init 878; flattened `add_mask` `type == 4` check 954 (`2688 B, al=591, mk=244`). Still BLOCKED on the
// link-wide inlining split (`0x192e60` expanded at entry while `0x193300` and `0x631f0` stay calls).
// M3 lane 13 r199 (H2M_FAST with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0 and
// 0x91e30, MATCH unless noted; control 871 at 2780 B; body unchanged). With the player loop as the call to the existing
// 0x63220 (re-measured 1012, 2608 B, the call out of line): the opening test as a named bool tested once 977 (2920 B:
// 0x63220 and its callees expand as in retail, but the session then goes on the stack, `push ebx` at 0x73530's call,
// and 0x73530 drops to 8); on main's written-out loop the same bool 1013 (2952 B, 0x73530 8); the validity test
// clearing the result with the type-5 scan in its else arm and one exit test 964 (2908 B, 0x73530 8); the opening as
// two early returns (null tests, then the capacity pair) 1012 (same code as one). So one test fewer ahead of the loop
// is enough to expand 0x63220, and that same change moves this function's session argument out of EAX.
// M3 lane 14 r203 (H2M_FAST with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0 and
// 0x91e30, all MATCH each run; control 871 at 2780 B, aligned 1016, masked 415; body unchanged): the party flag as
// `variant->type != 3` inside the team block 886 (2768 B); the excess as `imbalance - allowed > 0 ? imbalance - allowed :
// 0` 876 (masked 424); the player loop's test on `rating != NONE` 875; the team count and size left uninitialised and set
// to NONE in an else arm 881 (masked 559); the add loop's `count <= available` moved into the loop condition 871 (same
// code); the type-5 exit as `return false` 871 (same code). Still BLOCKED on the link's inline choices.
// M3 lane GA r77 (13 compiled untried fast trials with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0,
// 0x193250, 0x631f0 and 0x91e30 all MATCH throughout; control 871 at 2780/2828 B, fr 0xd0, al 1211, mk 508; body
// unchanged): split opening early returns (2-way or 3-way, or nested positive with else return false) 871 each (same
// code); split opening with `{ result = false; return result; }` + excess same 895 (2752 B, al 1184); split opening
// with real 0x63220 1012 (2608 B, fr 0xc4, 0x63220 stays a call); `long excess = 0; if (imbalance > allowed) excess =
// ...;` 872 (al 1178); that + result-first `ratings_allowed_imbalance` + `if (!balance_teams_by_count) result = false;`
// 908 (2744 B, al 1165, mk 488), + excess `{ result = false; return result; }` 925 (al 1124), + opening same 908;
// indexed `for` loops for both histogram passes (word histogram) 940 (2716 B, fr 0xd4, al 1076, mk 478); combined
// retail-shaped lower half with indexed `for` word histogram 894 (2764 B, al 1139, mk 434); scoped `machine_ids` +
// `long histogram[16]` memset + `if` excess 944 (2704 B, fr 0xb0, mk 462); excess tested inline without local 871
// (same code). Still BLOCKED on the link-wide inlining split.
// M3 lane 13 r203 (H2M_FAST with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x631f0 and
// 0x91e30, MATCH unless noted; control 871 at 2780 B; body unchanged): the opening's capacity tests with the getter
// calls on the left 871 (same code); its two variant-size calls in the other order 871 (same code); `!variant` tested
// first 871; the capacity getter called at each of its five uses 878 (2860 B, 0x73530 8); the top lookup taking the
// index accessor's result directly with the index local read again below it 861 (2800 B: a mix of direct and local
// reads, match-only; the top lookup still expands, the gain is positional); the index accessor called at every use
// (no local) 861 (2844 B, 0x73530 8). Still BLOCKED on the link-wide inlining split.
// M3 lane GA r81 (26 compiled untried fast trials across 2 batches + plain full-LTCG confirmation over all 22 functions in
// this file, 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193470, 0x631f0, 0x91e30, 0x0c2d00,
// 0x185be0 and 0x1c4590 all MATCH, 0x91f00 34, 0x24cf66 2; control 871 at 2780/2828 B, fr=0xd0, jt=6): KEPT 871 -> 841
// (-30 pts, 2812/2828 B, fr=0xd0, 0 lost): consistent existing matched `function_193470(variant)` at both sites
// (`use_parties` and `add_mask`, 857 at 2796 B alone) plus retail's three-way `add_mask` minimum (`variant->type <= 3 ? 1
// : (variant->type == 4 ? variant->field_5fc : variant->height)`), matching 0x7eace..0x7eb08 and placing `out->add_mask =
// (1 << available) - 1` at retail's 0x7ec66 tail. Also tried: cross-TU `variant_upper_place(variant)` inlines 0x193300
// (exact 7 jump tables; alone 865 at 2836 B, + 7 matched 0x193xxx accessors 874 at mk=428, + scoped long histogram 878 at
// fr=0xb0/mk=393, + 0x63220 969, + full retail 984 at fr=0xa4, + 2-term split 865, + 193470/4b0 893/866), all breaking
// matched 0x73530 (score 8) by moving session off EAX; all 7 matched 0x193xxx accessors keeping 0x193300 917 (+ add_mask
// predicates 871, + adding_group pos 879, + retail exits/balance 891, + long histogram 940, + 0x63220 1050); `add_mask`
// `193470`+`1934b0` 857 (+ 3-way min 847), `193470` alone 857, `1934b0` alone 883, all-5 `193470`+`1934b0` 884 (+ `1934d0`
// 884, + 3-way min 875), `!193490`+`1934b0` 881, `group_count = summary->machine_count` 879, `imbalance` ptr + accessors 886.
// M3 lane 15 r201 (H2M_FAST with 0x73530 and 0x63220, MATCH each run; control 841 at 2812 B). Diagnostics on the
// inline choices (not kept): one extra test ahead of the top variant lookup makes it a call as in retail 842 (2780 B;
// 0x193300 still called); on that, the capacity call tested after `!summary || !variant` (two tests ahead) expands
// 0x193300 as retail's jump table 850 (2832 B), after `!variant` alone 852, first in the chain 850 (2816 B), so at
// retail's three tests ahead our site is one level too cold; 0x631f0 redeclared as always inline here 850 (same code);
// the player loop's variant test removed around 0x631f0 857 (still a call). The player loop as the call to 0x63220
// 969 (2652 B: the top lookup becomes a call, 0x193300 and 0x63220 stay calls); on it the capacity after two tests
// 931, the type-5 block removed 1115, the player loop as `while` 1069 (0x63220 still a call each). Still BLOCKED on
// the link's inline choices. Body unchanged.
// M3 lane GB r82 (35 valid compiled untried fast trials across 3 batches + plain full-LTCG confirmation over all 22
// functions in this file, 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193470, 0x193400,
// 0x631f0, 0x91e30, 0x0c2d00, 0x185be0, 0x1c4590, 0x24cf66, 0x214ac0 and 0x214b80 all MATCH; control 841 at
// 2812/2828 B, fr=0xd0, jt=6, al=801, mk=514): KEPT 841 -> 832 (-9 pts, 2812/2828 B, fr=0xd0, jt=6, al=750, mk=482,
// 0 lost): replaced the file-local duplicate ratings_allowed_imbalance with existing matched function_193400 (alone 834
// at 2812 B, al=766, mk=497), wrote excess in retail's false-first polarity `out->imbalance <= function_193400(variant)
// ? 0 : out->imbalance - function_193400(variant)` (alone 841, al=787, mk=506; with function_193400 832, al=758, mk=492,
// matching all 31 instructions 0x7ea40..0x7ea92 verbatim), and wrote add_mask minimum as `variant->type > 3 ? (variant->type
// != 4 ? variant->height : variant->field_5fc) : 1` (with function_193400 834, al=758, mk=487; combined 832, al=750,
// mk=482, matching all 11 instructions 0x7eaea..0x7eb08 verbatim). Also tried on 841: function_1934b0 in add_mask 847
// (al=789, mk=494, moves else-if available > 0 to retail's tail; + 1933d0 max or if-min 847; + 193400 843; + 193400 +
// if-balance 868); function_193440 alone 864 (+ 193400 865, + 1934b0 874, + 1933d0/if-min 865); function_1933d0+1933a0
// 869 (al=662, mk=364); function_1934d0 alone 841; all matched 0x193xxx accessors together 886 (2756 B, al=612, mk=318);
// function_193400 + excess `if` 863 (fr=0xcc), + `> 3 ? == 4` min 834, + all 3 team sites 1934b0 879, + 1933d0 all 871
// (mk=394), + 1933a0 all 852 (mk=386), + 1934d0 at add_mask max 832; opening `{ result = false; return result; }` /
// add_mask `== false` / 1933d0 max on 841 841 each; excess early `{ result = false; return result; }` 860; `if (!balance)`
// 863; scoped long histogram 896 (fr=0xb0, al=761, mk=466); combo 859; moving `capacity > function_193300` to 3rd test
// expands 0x193300 (jt=7, 915/915/910, + scoped long histogram 865 at fr=0xb0, mk=453) but breaks matched 0x73530. Still
// BLOCKED on the link-wide inline split (opening 0x192e60 expanded vs 0x193300 and 0x631f0 called).
// M3 lane GD r22 (19 compiled untried fast source trials + 1 pragma diag with 0x73530, 0x63220, 0x631f0, 0x192e60,
// 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0 and
// 0x91e30 all MATCH throughout, 0x91f00 34; control 832 at 2812/2828 B, fr=0xd0, al=846, mk=391; body unchanged): on the
// 832 base, `add_mask` max via `function_1934d0` + `function_1933d0` 836 (`al=841, mk=387`); all `function_1933d0` +
// `add_mask` `1934d0` 851 (`2788 B, al=791, mk=355`); `if (!balance_teams_by_count) result = false;` 872 (`al=841, mk=382`;
// + `add_mask` `1934d0`/`1933d0` 860, `al=828, mk=377`; + all-3 `function_1934b0` 884, `al=821, mk=360`); `function_193440`
// 866 (`al=782, mk=379`); excess early `{ result = false; return result; }` 864 (+ balance `if` 886); single-exit
// `if (!summary || ...) result = false; else { ... if (result) ... }` 891 (`2760 B`; + `0x63220`/accessors/scoped long
// histogram 1054 at `2568 B, fr=0xa4`, `0x63220` still a call); single-exit `goto done;` 891 (+ `0x63220`/accessors/scoped
// long histogram 1054, identical to `if/else` single-exit); inverted `type != 3 && type != 4` in `add_mask` 832 (same
// code); 5-case `switch` helper for `add_mask` minimum with shared `case 1..3: return 1;` 832 (same code as `> 3 ? != 4`);
// result-first `ratings_party_spread` 859 (`al=757`); all matched `0x193xxx` accessors + result-first spread + balance `if`
// 890 (`2756 B, al=618, mk=303`); dropping `rating` local (`out->first[i]` / `summary->first[i]`) 919 / 883; `type == 4 ||
// type == 3` in `add_mask` 887; diag `#pragma inline_depth(1)` 832 (same code, top `0x192e60` still expands). Still BLOCKED
// on the link-wide inline split.
// M3 lane 12 r239 (H2M_FAST with 0x73530 (MATCH throughout) and 0x71730 (317 control); control 832 at 2812 B, fr 0xd0;
// body unchanged): retail reloads the output pointer from its argument slot at each use (0x7e288, 0x7e33a, 0x7e384)
// where ours holds it in EBX from entry. The output pointer read once through its address at the memset 857 (2796 B,
// 0x71730 391); that with the upper-capacity selector expanded through the existing always-inline selector 876 (2864 B,
// the session moves to the stack, 0x73530 8); the histogram as 16 longs with a memset at each clear (retail's two
// `rep stosd` of 0x10 dwords at frame+0x44) re-measured on this body 906 (2744 B, fr 0xb0); that with the output
// pointer read through its address 912; that with the opening exit as `{ result = false; return result; }` 906 (same
// code); that with the machine ids in their own block 906 (same code, fr 0xb0). Still BLOCKED on the link's inline
// choices (the opening 0x192e60 expanded, 0x193300 and 0x631f0 calls; retail the reverse).
// M3 lane 16 r245 (reduced-image screen with 0x73530, MATCH each run; control 832 at 2812 B): the first histogram fill
// as an indexed loop over the totals 895 (2748 B); `adding_group` declared at the party-mask block 868 (2792 B); the
// first team-type test written 3, 4, 5 831 (a test's operands reordered by score, not kept), both team-type tests that
// way 837; the two party-limit failures as one `||` test on this body 864 (2796 B). Still BLOCKED on the link's inline
// choices. Body unchanged.
// M3 lane 6 r300 (reduced-image screen with 0x73530 and 0x63220, MATCH unless noted; control 832 at 2812 B). Loop
// rating probes: the player loop as `while` 859 (2792 B; 0x631f0 still a call); the type-5 scan as `while` 832 (same
// code, so no site here sits at the threshold the preceding `for` would move); the output clear ahead of the three
// getters 832 (2828 B, the session then goes on the stack, 0x73530 8); the player value through the existing 0x63220
// 984 (2636 B: the top lookup becomes a call, 0x63220 stays one), with the player loop as `while` as well 984. Body
// unchanged; still BLOCKED on the link's inline choices.
// M3 lane GB r88 (20 untried fast trials across 2 batches with 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300,
// 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193470 and 0x91e30 all MATCH unless noted; control 832 at 2812/2828 B,
// fr=0xd0, +0x2; body unchanged): combining `function_1934b0(variant)` at `add_mask` with `if (function_1934d0(variant))
// maximum = function_1933d0(variant) - 1;` hits 829 (-3, under keep bar, 2808 B, exact rows 24 -> 36: reproduces retail's
// `0x7eace..0x7eb35` including `cmp edx, edx` and moves `else if (available > 0)` to the tail); adding `1934d0`/`1933d0`/
// `1933a0` in `balance_teams_can_add` 833 (2804 B; + `balance_teams_by_count` 830; + all-3 `1934b0` 875; + `if (!balance)`
// 866; + `193440` 874; + inline `switch` min 833; + scoped `long histogram` 910 at fr=0xb0; without `1934d0` 835); `829`
// + `if (!balance)` 863, + result-first spread 863; all `0x193xxx` accessors 883 (2756 B; + result-first spread + `if
// (!balance)` + `first` ternary + scoped `long histogram` 930 at 2708 B, fr=0xb0); on HEAD: `first` ternary 832, inline
// `excess` in `&&` 832, inverted `193470` 865, `out->imbalance = 0` first 862, unscoped `long histogram` 906 (fr=0xb0),
// result-first party helpers 874, `variant` after `capacity` 848 (breaks `0x73530`). Still BLOCKED on the link's inline
// choices.
// M3 lane GB r91 (19 untried fast trials + 1 repro across 2 batches with 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300,
// 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0 and 0x91e30 MATCH
// unless noted, 0x91f00 34; control 832 at 2812/2828 B, fr=0xd0, +0x2; body unchanged): `SUMMARY_MAX` with two `0x1931a0`
// calls in player loop 965 (`2680 B, fr=0xd4`; both `0x1931a0` stay calls) and on `829` (`1934b0` + `1934d0`/`1933d0` at
// `add_mask`) 904 (`2744 B, fr=0xd0`; + uniform `1934d0` 904); on `829`, uniform `1934d0` across all 4 sites, opening
// `{ result = false; return result; }`, and `first` ternary (`cmove`) all tie 829 (`2808 B`, `-3` under bar); opening +
// excess `{ result = false; return result; }` or excess `return false` 853 (`2796 B`); `193440` at all 3 team sites 868;
// uniform `1934d0`/`1933d0`/`1933a0` 879; `adding_group` after `available` 856; group pre-read `rating` 871 (`fr=0xd4`).
// Nested `if (result) { if (type == 5) ... if (result) ... }` single-exit with `0x63220` + matched `0x193xxx` accessors +
// scoped `long histogram[16]` reaches 851 (`2908 B, fr=0xb4, +0x7, calls=7, jt=8`, inlining `0x63220`/loop `0x192e60`/
// `0x631f0`/first `0x1931a0`, but also expanding top `0x192e60` and `0x193250` and breaking `0x73530` to 8 via `ret 8`;
// + early excess return 870; with `word histogram` + `829` 962; with `long histogram` + `829` 911; with `!summary ||
// !variant || cap > 193300` order 1004, `jt=9`; flat `t09` repro 946, early type-5 return 944, opening-only on `829` 980,
// all `0x73530` 8). Still BLOCKED on the link's inline choices.
// M3 lane 14 r210 (H2M_FAST with 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250,
// 0x193400, 0x193470 and 0x91e30, MATCH each run; control 832): the result flag declared first 832 (same code); the
// type-5 exit as `return false` 832 (same code); the adjusted rating started from `rating` 844 (2800 B); the two type
// 3/4/5 blocks as one 878 (2780 B); the machine-id copy written last in the group loop's head 844. Still BLOCKED on the
// link's inline choices. Body unchanged.
// M3 lane GC r33 (18 compiled untried fast trials across 2 batches with 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300,
// 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0 and 0x91e30 MATCH
// unless noted, 0x91f00 34; control 832 at 2812/2828 B, fr=0xd0, +0x2; body unchanged): splitting the 5-way opening via
// `bool valid = summary && summary->player_count <= capacity && variant;` expands both `0x193300` and `0x1932c0` (`jt=10`
// on HEAD 1058 at 3020 B; with `{ result = false; return result; }` or split `0x1932c0` `if` on `829` 963 at 2928 B,
// `jt=8`; on `nested if (result)` + `0x63220` + matched `0x193xxx` + scoped `long histogram[16]` 1030 at 2968 B, exact
// `fr=0xb4, first=+0x8, al=537, mk=277, jt=10`, expanding both `0x193300` and `0x63220` together, or 1074 with `else if`
// `0x1932c0` + early type-5 return), all moving `session` off `EAX` (`ret 8`, breaking `0x73530` to `8`). Other `0x63220`
// + `0x193xxx` + scoped `long histogram[16]` trials: two opening early `{ result = false; return result; }` + `if (result)`
// after type-5 1053 (`2568 B, fr=0xa4, 0x73530` MATCH); positive `if (summary && ...) ... else result = false;` + early
// type-5/excess exits 1029 (`2592 B, fr=0xa4, 0x73530` MATCH); `nested if (result)` + early type-5/excess exits 979
// (`2928 B, fr=0xb4, +0x7, mk=279, 0x73530` 8); `nested if (result)` on HEAD player loop + `829` 991 (`2956 B, fr=0xd4,
// 0x73530` 8). On `829` (all 16 peers MATCH): `!function_1934b0` else-first, positive `if (out->rated_count)`, split
// `variant->type != 5`, nested `if (result)` tail, and `1u <<` masks all tie 829 (`2808 B`); `function_1934b0` at team2
// only 875; `result &= (memcmp(...) != 0)` 828 (`2828 B`, -4 under bar, worsens `al 728 -> 755`); `identity` ptr 857;
// group zero order 868. Still BLOCKED on the link-wide inline split.
// M3 lane GD r38 (12 compiled untried fast trials with 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0,
// 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0 and 0x91e30 all MATCH
// throughout; control 832 at 2812/2828 B, +0x2, fr=0xd0; body unchanged): on the `1934b0`/`1934d0`/`1933d0` `add_mask`
// base, positive single-exit `if (...) { if (type == 5) ... if (result) { ... } } else result = false;` keeps `session`
// in `EAX` (`ret 4`, `0x73530` MATCH, unlike `nested if (result)`/`bool valid`) across flat/split-2/split-3 cap guards,
// but leaves `0x63220` out-of-line: flat/split2/split3 + `0x63220` + scoped `machine_ids` + `long histogram[16]` 990
// each (`2632 B, fr=0xa4, al=898, mk=520`); flat/split2 on HEAD player loop 856 (`word histogram`, `2792 B, fr=0xd0`) /
// flat `long histogram` 911 (`2748 B, fr=0xb0, mk=374`). Plain `for (long i = 0; i < out->group_count; i++)` on both
// histogram loops cuts aligned/masked diffs (`907` at `2752 B, fr=0xd4, al=868, mk=367`; with scoped `long histogram`
// `878` at `2780 B, fr=0xb0`); chained `NONE` init, scoped `machine_ids` (`word histogram`), and `type != 3 && type != 4`
// first in `add_mask` each hit `831` at exact `2828/2828 B` (`fr=0xd0`, `-1` under bar; scoped `long histogram` `883` at
// `2780 B, fr=0xb0`). Still BLOCKED on the link's cross-TU inline choices (`0x192e60` inlined vs `0x193300`/`0x193400`/
// `0x63220` called).
// M3 lane GC r37 (24 compiled untried fast trials across 2 batches with 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300,
// 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0 and 0x91e30 MATCH
// unless noted, 0x91f00 34; control 832 at 2812/2828 B, +0x2, fr=0xd0; body unchanged): splitting the opening guard via
// `bool has_summary = summary && summary->player_count <= capacity;` reproduces retail's exact 7-jump-table opening
// split (`0x193300` inlined at 0.25 freq while `0x1932c0` stays an out-of-line call at 0.125 freq), on HEAD 876 (`2868 B,
// jt=7`), on `829` 893 (`2876 B, jt=7`; positive single-exit 854 at `2848 B`), and on `0x63220` + scoped `long
// histogram[16]` + matched `0x193xxx` + result-first `ratings_party_spread` 976 (`2648 B, fr=0xa4, jt=7`; positive
// single-exit 1000 / `if (has_summary)` 1002; with `nested if (result)` 988 / early type-5 1036 / early excess 919 at
// `fr=0xb4, +0x7, jt=9`), all moving `session` off `EAX` (`ret 8`, breaking `0x73530` to 8) because the inlined top
// `0x192e60` takes `EDI`. Pure 2-branch or 3-branch `if/else if` setting `result = false;` + `nested if (result)` +
// `0x63220` + scoped `long histogram[16]` + matched `0x193xxx` + result-first `ratings_party_spread` drops to 828 at
// exact `fr=0xb4` (`2892 B, +0x7, calls=7, jt=8`, breaking `0x73530` to 8 via `ret 8`, NOT kept). Clean `ret 4` trials
// (all 16 peers MATCH): two separate early-return `if`s on HEAD 832 (same code) / on `829` 829 (same, also split cap
// `if`s 829, -3 under bar); single-exit `goto done` on `829` 850; `if (!balance)` on `829` 863 (+ `193440` 870, + all-3
// `1934b0` 874, + `1933d0`/`1933a0`/result-first spread 883); result-first `ratings_party_spread` alone on `829` 863;
// `for (i < summary->player_count)` 861 (`fr=0xd4, ret=8`, `0x73530` 8); `0x63220` + scoped `long histogram[16]` with
// `{ result = false; return result; }` or split cap `if`s 1041 / positive nested 2-stage `if` 1065 (`fr=0xa4`). Still
// BLOCKED on the link's cross-TU inline split (`0x192e60` top call vs `0x193300`/`0x63220` inlined).
// M3 lane GB r100 (21 compiled untried fast trials across 2 batches with all 16 matched peers 0x73530, 0x63220,
// 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0,
// 0x1933a0, 0x1933d0 and 0x91e30 MATCH throughout, ret 4, 0 caveats; control 832 at 2812/2828 B, fr=0xd0, al=500,
// mk=283; body unchanged): on the `829` (`1934b0` + `1934d0`/`1933d0` at `add_mask`, `2808 B, al=491, mk=274`) base,
// chained `NONE` init, scoped `machine_ids[16]`, both together, and `1934b0` at team1 only all tie 829 (`2808 B`);
// `1933d0` in `balance_teams_can_add` only 828 (`2808 B, mk=266`, -4 under bar; `1933a0` only 834); indexed `for` on
// hist1 only 828 (`2808 B, mk=269`, -4 under bar; + `can_add` `1933d0` 832 at `2804 B, mk=260`; on HEAD 895 at `2748 B,
// fr=0xd4`); `1933d0`/`1933a0` in `group_mask` 866 (`2792 B, mk=250`), party+`group_mask` 875 (`2776 B, al=437, mk=217`);
// consistent full-function `1933d0` or `1933d0`+`1934d0` 870 (`2788 B, al=457, mk=216`) and `1933a0` 866 (`2792 B,
// mk=218`); `193440` at `teams =` only 857 (`2796 B`), at `parties >/<` only 821 (`2808 B, al=509, mk=323`, NOT kept:
// inconsistent partial swap worsening `al`/`mk`); inverted outer `add_mask` 844; ternary group average 834 (HEAD 834);
// chained `NONE` + `adding_group` after `player_count` 856. Still BLOCKED on the link's cross-TU inline split.
// M3 lane GB r103 (17 compiled untried fast trials across 2 batches with all 16 matched peers 0x73530, 0x63220,
// 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0,
// 0x1933a0, 0x1933d0 and 0x91e30 MATCH unless noted, 0x91f00 34; control 832 at 2812/2828 B, fr=0xd0, ret 4,
// al=500, mk=283; body unchanged): setting `result = false;` at the opening then `if (!result) return result;`
// (rejoining before the exit so the player loop stays hot) on HEAD 1011 (`2980 B, fr=0xd4, ret 8, calls=6, jt=8,
// mk=228`, `0x73530` 8; same for `result = summary && ...; if (!result) return result;`), on `829` 1017 (`2984 B,
// mk=216, 0x73530` 8), on `0x63220` only 1006 (`2948 B, fr=0xd4, mk=234`), on `0x63220` + scoped `long histogram`
// 972 (`2916 B, fr=0xb4, +0x7, mk=219`), and on `0x63220` + matched `0x193xxx` + scoped `long histogram` 969
// (`2916 B, exact fr=0xb4, +0x7, calls=6, jt=8, al=631, mk=205`, same across `result = summary && ...`, 2-stage
// `else if`, 5-way `else if`, and 3-way `if/else`, all expanding `0x63220` completely along with top `0x192e60` and
// `0x193250`, breaking `0x73530` to 8 via `ret 8`); placing the type-5 scan in `else if (variant->type == 5)` before
// `if (!result) return result;` on `0x63220` + matched `0x193xxx` + scoped `long histogram` hits 945 (`2900 B, exact
// fr=0xb4, +0x7, calls=7, jt=8, al=587, mk=207`, reproducing retail's exact `0x63220` first-inlined / second-called
// `0x1931a0` split, without `0x193xxx` 947, still `ret 8` / `0x73530` 8). Clean `ret 4` trials (all 16 peers MATCH):
// 5 separate opening `if (...) { result = false; return result; }` on HEAD 873 (`2784 B, fr=0xd0, mk=240`), on
// `0x63220` + `0x193xxx` + scoped `long histogram` 1107 (`2512 B, fr=0xa8`, same for 5 separate `return false`),
// 2-way or 3-way early `return false` splits on `0x63220` 1072 (`2544 B, fr=0xa8`). Still BLOCKED on the link's
// cross-TU inline split (`0x192e60` top expansion vs `0x193300`/`0x63220`).
// M3 lane GB r105 (25 compiled untried fast trials across 3 batches with all 16 matched peers 0x73530, 0x63220,
// 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0,
// 0x1933a0, 0x1933d0 and 0x91e30 MATCH throughout, ret 4, 0x91f00 34; control 832 at 2812/2828 B, +0x2, fr=0xd0,
// c=9, jt=6, al=1373, mk=482; body unchanged): untried opening splits (`2-vs-3`, `2-vs-3 { result = false; return
// result; }`, `1-vs-4`, `1+1+3`, positive `if (...) ; else { result = false; return result; }`, and 2-stage positive
// `else { result = false; return result; }`) all tie 832 on HEAD (`2812 B, c=9, jt=6`) and 972 on `829` + `0x63220` +
// scoped `long histogram[16]` (`2648 B, fr=0xa4, c=8, jt=6`; 1-stage/2-stage positive wrap with early type-5 return
// `972`/`987`). Retail exit topology (opening `{ result = false; return result; }` + type-5 `if (result)` + excess
// `{ result = false; return result; }`): 901 on HEAD (`2744 B, al=1175, mk=463`), 887 on `829` (`2764 B, al=1030,
// mk=465`; without excess early return `870`), 1000 on `0x63220` + scoped `long histogram[16]` (`2620 B, fr=0xa4,
// al=935`); excess early `{ result = false; return result; }` alone on HEAD `864` (`2780 B, al=1094`). Clean `ret 4`
// body variants: group-loop local `total`/`rated`/`sum` accumulators 830 on HEAD (`2828/2828 B, mk=472`, -2 under bar;
// `838` on `829`), `adding_group` before `out->player_count` `843`, `if`-form min/max `865` HEAD / `878` `829`, no
// `rating` local `919` (`2728 B, mk=462`), inline excess on `829` `870`, `if/else if` add_mask minimum on `829` `868`,
// `1934d0`+`1933d0` at `add_mask` only on HEAD `836`, chained `NONE` + `mask=0` `832`. Still BLOCKED on the link's
// cross-TU inline split.
// M3 lane 5 r308 (reduced-image screen with the sixteen peers 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0,
// 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0 and 0x91e30, MATCH unless
// noted; control 832 at 2812/2828 B, +0x2, the top 0x192e60 expanded where retail calls it): the variant assigned
// inside the opening test as its first operand (`!(variant = function_192e60(variant_index)) || !summary || ...`)
// 933 (2712 B; the lookup still expands, and 0x73530 loses a point); the group count in a named local used by both
// group loops' bounds 843 (2800 B); `adding_group` declared at the mask clears instead of ahead of the player loop
// 868 (2792 B); the type-5 scan as a guarded do-while (`if (summary->machine_count > 0) { i = 0; do { ... } while
// (++i < summary->machine_count); }`) 846 (2816 B); the party loop as `while (remaining-- > 0)` 859 (2792 B). Body
// unchanged.
// M3 lane 13 r215 (reduced-image screens with the sixteen peers 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300,
// 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0 and 0x91e30,
// MATCH unless noted, 0x91f00 34; control 832 at 2812/2828 B, +0x2; body unchanged). Reading: retail holds the
// summary's player count in EBX from the opening test (`mov ebx, [esi + 0x184]; cmp ebx, edi`) through `available`
// (`sub ecx, ebx`), across the type-5 scan, and re-reads it only for the output count. Ours compares on the memory
// operand and re-reads it twice, which leaves EBX to the output pointer from entry; retail loads the output pointer at
// each use (EDI at the clear, EAX at the header stores, EBX at the player loop). Re-measured on today's body: the
// opening as `result = false` with the type-5 scan as its `else if` ahead of one `if (!result) return result;`, the
// player value through the existing 0x63220 and a long histogram 904 (2868 B, frame 0xb4 as retail, first difference
// +0x7; the top lookup still expands, its pointer takes EDI, the output pointer EBX and the session EBP, so the
// session is a stack argument and 0x73530 drops to 8); with the word histogram 986 (2932 B). New forms: the count
// assigned to a local inside the opening test and used for `available` 920 (2728 B, frame 0xd4: the count takes EBX,
// the output pointer moves to EBP from entry, the session keeps EAX); the same on the 904 form 903 (the session still
// on the stack). On the 904 form: the output clear moved below the failure exit (diagnostic, a behaviour change) 905
// (the output pointer is still loaded into EBX at entry, so the clear is not what starts its range); the lookup below
// the summary and capacity reads (diagnostic, not retail's order) 852 (2852 B: the session arrives in ECX, 0x73530 1);
// the type-5 scan on a cursor with a down counter 892. So on the 0xb4 forms the session loses its register to the
// output pointer's entry range whichever statement uses the output first. Still BLOCKED on the link's inline choice
// for the top 0x192e60.
// M3 lane GA r118 (11 compiled untried fast source trials + 1 flag diag with 0x73530, 0x63220, 0x631f0, 0x192e60,
// 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0 and
// 0x91e30 MATCH unless noted, 0x91f00 34, 0 caveats; control 832 at 2812/2828 B, +0x2, fr=0xd0, ret 4, c=9, jt=6,
// st=751, mk=483; body unchanged): `do { ... break; } while (0);` single-exit on HEAD 1113 (`3036 B, fr=0xd4, ret 8,
// c=5, jt=10, 0x73530` 8) and on `0x63220` + matched `0x193xxx` + scoped `long histogram[16]` + `if (!balance)` 975
// (`2940 B, fr=0xb4, +0x8, ret 8, c=5, jt=10, st=512, mk=309, 0x73530` 8, same with or without excess `break`, expanding
// `0x193300`, `0x1932c0`, `0x63220` and `0x193250` while top `0x192e60` still expands); 2-branch `if/else if` +
// `nested if (result)` + `0x63220` + matched `0x193xxx` + result-first spread + scoped `long histogram[16]` +
// `if (!balance)` 828 (`2864 B, fr=0xb4, +0x7, ret 8, c=7, jt=8, st=502, mk=264, 0x73530` 8; diag `/Ob1` identical 828,
// confirming `/Ob1` on this file does not block LTCG expansion of `0x192e60`); `bool has_summary` + early `return false`
// + `0x63220` + matched `0x193xxx` + scoped `long histogram[16]` 961 (`2664 B, fr=0xa4, ret 8, c=6, jt=7, 0x73530` 8).
// Clean `ret 4` trials (all 16 peers MATCH): `0x63220` + matched `0x193xxx` + scoped `long histogram[16]` with opening
// early `return false` (1-way or 2-way split cap) + nested type-5 `if (result)` 1092 each (`2528 B, fr=0xa8`); non-const
// `summary` + `result` initialized after `memset` 832 (same code); `829` base + `result` after `memset` + nested type-5
// `if (result)` 841 (`2796 B`); `829` + scoped `machine_ids` + `memset` word histogram 865 (`2792 B`); `829` + `0x63220`
// 972 (`2648 B, fr=0xc4`, top `0x192e60` still expands on the 18-VA reduced image). Still BLOCKED on top `0x192e60`.
// M3 lane GB r116 (14 compiled untried fast source trials + 1 inline-depth diag with 0x73530, 0x63220, 0x631f0,
// 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0,
// 0x1933d0 and 0x91e30 MATCH unless noted, 0x91f00 34, 0 caveats; control 832 at 2812/2828 B, +0x2, fr=0xd0, ret 4;
// body unchanged): clean `ret 4` trials (all 16 matched peers MATCH): consistent all-5 matched `0x193xxx` accessors
// (`193440`/`1933d0`/`1933a0`/`1934d0`/`1934b0`) 878 (`2756 B, c=10, mk 981 -> 806`), `if (out->rated_count > 0)`
// first 832 (same code), indexed `for` on second histogram only 920 HEAD / 918 on `829` (`fr=0xd4`), `if (type == 4)`
// add-mask minimum 869 HEAD / 925 on `829` + indexed first histogram, cached `max_imbalance` local 957 (`jt=5`),
// `type >= 3 && type <= 5` range test 874, `summary->players[i].words[2]` in player loop 844, `829` + indexed first
// histogram + group-loop accumulators 899 (`fr=0xd4`), and `0x63220` + scoped `long histogram[16]` with `memset` before
// `capacity` 1102 (`2520 B, fr=0xa8`, `0x63220` stays a call). `ret 8` trials (breaking `0x73530` to `8`): all 3 loops
// bounded by `summary->player_count`/`machine_count` 856 (`fr=0xd0`), and `0x63220` + scoped `long histogram[16]` with
// 3-term `bool valid` and early `return false` or `{ result = false; return result; }` 870 each (`2844 B, fr=0xa4,
// c=6, jt=10`, expanding `0x193300`/`0x1932c0`/`0x63220` while top `0x192e60` still expands). Diagnostic `#pragma
// inline_depth(1)` around the function ties 832 (same code). Still BLOCKED on the link's cross-TU inline split.
// M3 lane GC r54 (14 compiled untried fast trials across 2 batches with 0x73530, 0x63220, 0x631f0, 0x192e60,
// 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0 and
// 0x91e30 MATCH unless noted, 0x91f00 34, 0 caveats; control 832 at 2812/2828 B, +0x2, fr=0xd0, ret 4; body unchanged):
// clean `ret 4` trials on HEAD (all 16 matched peers MATCH): splitting `if (!summary)` + `long player_count =
// summary->player_count` for opening and `available` 920 (`2728 B, fr=0xd4`, same 920 with `{ result = false; return
// result; }`; also using `player_count` for `out->player_count` 856 at `fr=0xd0, ret 8`, `0x73530` 8); scoped
// `machine_ids[16]` + `long histogram[16] = {0}` keeping pointer loops 889 (`2764 B, fr=0xb0, mk=447`; on `829` 889
// at `2752 B, fr=0xb0, mk=419`; + split `player_count` 937 at `2712 B, exact fr=0xb4, +0x8, ret 4`, moving `out` off
// `EBX` while keeping `session` in `EAX`); excess early `return false` 864 (`2780 B, al=1094`); `if (!balance)` +
// excess `{ result = false; return result; }` 886 (`2760 B, al=1028`); flipped `rating > out->maximum`/`rating <
// out->minimum` polarity and group-loop `id` pointer both tie 832 (`2812 B`). On `0x63220` + matched `0x193xxx` +
// scoped `long histogram[16]` + `if (!balance)` + `nested if (result)`: split `player_count` 836 (`2836 B, fr=0xb8,
// jt=8, ret 8, 0x73530` 8); `memset` before `capacity` 921 (`2896 B, fr=0xb4, +0x7, c=7, jt=8, ret 8, 0x73530` 8);
// opening `{ result = false; return result; }` + `if (result)` after type-5 (with or without split `player_count`)
// 1116 each (`2504 B, fr=0xa8, c=7, jt=6, ret 4`, all 16 peers MATCH). Still BLOCKED on the link's cross-TU inline split.
// M3 lane 7 r290 (reduced-image screens with the same sixteen peers, MATCH each run, 0x91f00 34; control 832 at
// 2812/2828 B, +0x2): the rating lookup's index bounds as one unsigned compare 856 (2800 B); the group's highest value
// looked up through the copied `out->groups[i]` 859 (2796 B); the group loop's test as `i == out->groups[j]` 832 (the
// compare's operands swap, same count); the group average summed from `summary->first[j]` 882 (2744 B); the team size
// divided by a second `ratings_variant_teams(variant)` call 831 (2832 B, aligned 973 -> 984, so not a gain). Still
// BLOCKED on the top 0x192e60 inline. Body unchanged.
// M3 lane 6 r307 (reduced-image screens with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0 and 0x631f0, all MATCH;
// control 832 at 2812 B, aligned 973, masked 391). Retail's party histogram is sixteen dwords (`rep stosd` with 0x10,
// cells read as `[esp + eax*4 + 0x40]`). Forms: `long histogram[16] = {0}` alone 889 (2764 B, masked 359); the player
// value through the matched 0x63220 984 (2636 B, it stays a call); both 975 (2648 B); the group clamp as a max that
// calls 0x1931a0 twice 965 (2680 B); the long histogram with its first pass as a plain indexed loop 875 (2768 B).
// Still BLOCKED on the link's inline split. Body unchanged.
// M3 lane 14 r217 (reduced-image screens with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0 and 0x631f0, MATCH each run;
// control 832 at 2812 B). The two team-type tests merged into one block (teams, team size and the balance together)
// 878 (2780 B); the party flag passed straight to the balance call 868 (2780 B); the type-5 exit as `return false` 832;
// the rating variant as a conditional expression 832 (both the same code); the variant's type in a named local used at
// every test 860 (2836 B). Still BLOCKED on the top 0x192e60 inline. Body unchanged.
// M3 lane 5 r313 (fast screen with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0, 0x631f0 and 0x192db0, MATCH unless
// noted; control 832 at 2812/2828 B, +0x2, aligned 973, masked 391). Calls in ours: 0x1934f0 (the top lookup
// expanded), 0x193300, 0x1932c0, 0x1934f0, 0x631f0, 0x1931a0, 0x91e30, 0x193250, 0x91f00; retail: 0x192e60,
// 0x1932c0, 0x1934f0, 0x1931a0, 0x91e30, 0x193250, 0x91f00 (0x193300 and 0x631f0 expanded). Forms: the type-5 scan as
// a `while` loop 832; the scan's `if (!result) return result;` after the type-5 block 832 (both the same code);
// `available` from `out->player_count` after the output count's store 918 (2728 B, 0x73530 8); the loop's lookup
// through the existing 0x192db0 889 (2752 B: the call stays out of line and the top lookup still expands); the same
// as a conditional initialiser 894. Still BLOCKED on the link's inline choice for the top 0x192e60. Body unchanged.
// M3 lane 1 r232 (fast screens; control 832 at 2812/2828 B, +0x2): the opening test split into two `if`s 832; three
// separate opening `if`s 832; the variant's null test ahead of the count test 832 (all three the same code); the
// variant lookup after the summary and capacity reads 818 (2816 B) but 0x73530 1 (the session then arrives in ECX, not
// EAX; lead only); the player's adjusted value started from `rating` in place of a second `summary->first[i]` read 844
// (2800 B). Still BLOCKED on the link's inline choice for the top 0x192e60. Body unchanged.
// M3 lane 15 r216 (fast screens with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0 and 0x631f0, MATCH unless noted;
// control 832 at 2812/2828 B, +0x2): the write-only group id copy dropped 958 (2676 B, first difference +0x0: the frame
// shrinks below retail's); the result flag declared after the opening test 851; the output cleared ahead of the flag 832
// (same code); the adding-group flag declared at the party-mask block 856 (2792 B); the top lookup taking the getter
// directly with the variant index read again ahead of the player loop 894 (2744 B; 0x73530 8). Still BLOCKED on the
// link's inline choice for the top 0x192e60. Body unchanged.
// M3 lane 2 r219 (fast screens with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0 and 0x631f0, MATCH each run;
// control 832 at 2812/2828 B, aligned 973). The opening tests, the player loop's copies and the group loop already
// follow one order statement by statement; forms: the adding-group flag declared right after `available` 843 (aligned
// 972); the identity's two-bit exclusion test through a file-local inline predicate at both loops 832 (same code); the
// group loop's rating read into a local ahead of the exclusion test 866 (2784 B, aligned 944); the first and third
// together 866; the first and second together 843. Still BLOCKED on the link's inline choice for the top 0x192e60.
// Body unchanged.
// M3 lane 13 r223 (fast screens, then the plain check): 0x91f00 now matches with its parameters as (extra count, team
// count, team size, party flag, minimum, maximum, use-parties flag, maximum imbalance, player count, party list), so
// the one call here passes them in that order. The call's set-up is then retail's instruction for instruction (the
// party list's base loaded first, the seven pushes with their two reloads, the player count read, `add ecx, 0x194`,
// the extra count moved last; one register and the frame offsets apart), where it used to form the list with one
// `lea` after the pushes. The positional count rises 832 -> 855 because the body is now 2796 B (was 2812; retail
// 2828) and the rows after the call shift; aligned with branch targets masked, 285 rows agree where 277 did.
// Nothing else in this body changed. Still BLOCKED on the link's inline choice for the top 0x192e60.
// M3 lane 2 r221 (fast screens with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0 and 0x631f0, MATCH unless noted;
// control 855 at 2796/2828 B, +0x2). The call list differs in three choices: ours expands the top 0x192e60 and calls
// 0x193300 and 0x631f0, retail calls the top lookup and expands the other two (its loop copy of 0x192e60 sits in the
// expanded player value). Forms: the result flag declared first 855 (same code); the output cleared first 843 (2812 B,
// 0x73530 8); the capacity read first 842 (2812 B, 0x73530 8); the summary read first 844 (2812 B, 0x73530 8); the
// type-5 machine scan as a `while` loop 855 (same code). Each 0x73530 loss is the session arriving in another register.
// Still BLOCKED on the link's inline choice for the top 0x192e60. Body unchanged.
// M3 lane 2 r223 (fast screens with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0 and 0x631f0, MATCH unless noted;
// control 855 at 2796/2828 B, +0x2): the overall average's test in positive order (`if (out->rated_count)` first) 855
// (same code); the add loop's maximum as one conditional initialiser 863 (2792 B); the spread and party-count tests joined
// with `||` into one `result = false` 867 (2792 B); the group's total count stepped ahead of the rated test 855 (same
// code); `available` declared at the excess block 813 (2840 B) but 0x73530 8 (the session arrives in another register;
// a declaration moved later, match-only). Still BLOCKED on the link's inline choice for the top 0x192e60. Body unchanged.
// M3 lane 5 r320 (fast screens with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0 and 0x631f0, MATCH each run;
// control 855 at 2796/2828 B, +0x2). In retail every matched caller of 0x192e60 but 0x6fa60 calls it out of line, as
// our link does; only this function's top site is expanded by ours. Forms: the variant index as a conditional
// expression on the session's live state 854 (2796 B); as 0x73530 writes it (NONE, then the field under the state
// test) 855 (same code); each of those with the player loop through the existing 0x63220 987 / 986 (2636 B: 0x63220
// stays a call); the capacity test through a file-local inline of 0x193300's switch 855 (same code: it is not
// expanded either), with the 0x63220 loop 986. Still BLOCKED on the link's inline choice for the top 0x192e60. Body
// unchanged.
// Using session_summary_get_player_value, scoped IDs and dword counts with the regular / inline
// upper bound gives lookup on roster and capacity 816/816, null then assign 855/855,
// roster before index 818/818. Roster after variant 991/991, after both bounds 1013/1013.
// NOT kept: these lose 0x6d4c0 and 0x73530. Lookup on roster presence 859/859.
// For a selected index, roster after variant 854/854, all three queries 855/808, separate
// size and machine exits 888/967, just the variant and roster 857/854, admission inside
// the guard 884/951, early missing-index return 969/936. Exit on excess alone, also clear
// on balance failure or also exit before the mask. Roster first 859/921/859, selected index
// 844/954/844, original lookup order 992/1032/992. NOT kept: order and an extra index test.
// The 808 form has frame 0xb4 and ret 4 but still expands 0x193250 and adds 28 bytes.
// M3 lane 5 r321 (fast screen with 0x73530, 0x63220, 0x192e60, 0x193300, 0x1932c0 and 0x631f0, MATCH unless noted;
// control 855 at 2796/2828 B). Forms: the loop's written-out lookup as a call to 0x192e60 962 (2676 B); `result`
// assigned true after the clear 855 (same code); no index local, the session's index getter read at the top call and
// at each loop use 885 (2876 B, 0x73530 8); the type-5 scan's exit as `return false;` 855 (same code); the opening test
// split in two returning tests (summary/count/variant, then the capacity bounds) 855 (same code). Still BLOCKED on the
// link's inline choice for the top 0x192e60. Body unchanged.
// M3 lane 1 r241 (fast screen with 0x73530, 0x63220, 0x192e60, 0x193300 and 0x1932c0, MATCH unless noted; control 855 at
// 2796/2828 B). The free-slot count `available` declared just ahead of the excess test instead of after the admission
// tests 813 (2840 B) but 0x73530 then 8 (a declaration moved later and a matched caller lost: lead only); the rating
// scan's `lower` walk as an empty-body `for` 855; the team size computed from the team count assigned inside its
// division 855; the team-type test written 3, 4, 5 855; the rated extrema ternaries written rating first 855 (the 855s
// the same code). Still BLOCKED on the link's inline choice for the top 0x192e60. Body unchanged.
// M3 lane GA r124 (17 untried post-0x91f00 compiled fast trials across 2 batches with 17 matched peers 0x73530,
// 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0,
// 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, 0 caveats; control 855 at 2796/2828 B, +0x2,
// fr=0xd0, ret 4; body unchanged): clean `ret 4` forms (all 17 peers MATCH): a file-local 5-case minimum switch helper
// ties `855` (same code); `if (!balance_teams_by_count)` `861` (`2800 B`); `function_1934b0` at all 3 team-type sites
// `864` (`2796 B, mk=339`); all 5 matched `0x193xxx` accessors `866` (`2788 B, mk=321`); early excess `{ result =
// false; return result; }` `868` (`2776 B`); `if (!balance)` + early excess (with or without early opening result)
// `875`; combined `0x193xxx` + `if (!balance)` + early exits `867` (same `867` with 5-case minimum switch); + scoped
// `machine_ids` + `long histogram[16]` `889` indexed (`fr=0xb0, mk=280`) / `900` pointer (`fr=0xb0, mk=273`); + split
// `player_count` `959` (`fr=0xb4, +0x8, ret 4, al=709, mk=278`); calling matched `0x63220` `1017` (`fr=0xc4`) / `1085`
// (`fr=0xa8`). Single-exit `0x63220` + `0x193xxx` + `long histogram` (`fr=0xb4, +0x7, ret 8, 0x73530` 8, top `0x192e60`
// still expanded): `else if (type == 5)` `872` (`2908 B, mk=307`, `941` without early excess), `if (result && type == 5)`
// `954` (`2940 B, mk=265`). Still BLOCKED on the link's inline choice for top `0x192e60`. Body unchanged.
// M3 lane 1 r242 (H2M_FAST with 0x73530, 0x63220, 0x192e60, 0x193300 and 0x1932c0, all MATCH each run; control 855 at
// 2796 B): the capacity as `long const` 855 (same code); the index and variant as const 855 (same code); the machine
// value looked up with the group just stored to `out` (a second path to the same value, match-only) 849 (2780 B); the
// machine-user scan's test as `memcmp(...) == 0` 855 (same code); the rating read after the identity and group copies
// 855 (same code). Still the link's inline choices at the top lookup and the capacity switch. Body unchanged.
// M3 lane GB r124 (10 untried compiled clean fast trials with all 17 matched peers 0x73530, 0x63220, 0x631f0, 0x192e60,
// 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30
// and 0x91f00 MATCH each run, 0 caveats; control 855 at 2796/2828 B, +0x2, fr=0xd0, 835/798 insns, al=791, mk=454; body
// unchanged): `long player_count = summary->player_count;` reused for `available` 922 (`2724 B, fr=0xd4, al=714, mk=443`);
// `adding_group` declared after `available` 857 (`2796 B, 834 insns`); group loop `long rating = out->first[j];` before
// guest test 881 (`2780 B, fr=0xd4, al=774`); `if (ratings_party_limited(variant))` for add_mask maximum ties 855; all
// four combined 881 (`2780 B, fr=0xd4, al=774`); plain indexed histogram loops with `word histogram[16]` 902 (`2756 B,
// fr=0xd4, al=724, mk=444`), and with scoped `machine_ids` + `memset` `long histogram[16]` 940 (`2712 B, +0x8, exact
// fr=0xb4, al=666, mk=423`); `if (ratings_party_limited)` + `if (!balance_teams_by_count)` + early excess `{ result =
// false; return result; }` 875 (`2784 B`); early excess plain `return false;` 868 (`2776 B, al=789, mk=452`); `if/else`
// add_mask minimum 855 (`2796 B, al=799, mk=464`). Still BLOCKED on the link's inline choice for top `0x192e60` and
// out-of-line `0x193300`/`0x631f0`. Body unchanged at 855.
// M3 lane GA r128 (16 compiled untried post-0x91f00 fast trials with all 17 matched peers 0x73530, 0x63220, 0x631f0,
// 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0,
// 0x1933d0, 0x91e30 and 0x91f00 MATCH throughout, ret 4, 0 caveats; control 855 at 2796/2828 B, +0x2, fr=0xd0, al=945,
// mk=365; body unchanged): `function_1934b0` + `1934d0`/`1933d0` at `add_mask` (`829` form on 855 base) 859 (`2804 B,
// al=925, mk=344`; + `first` ternary + chained `NONE` 859); `function_193440` at all 3 sites 865 (`2792 B, al=897`);
// `function_1933d0`/`1933a0` at all sites 861 (`2788 B, al=861, mk=333`); result-first `ratings_party_spread` 867 (`2792
// B, al=878`); all 5 matched `0x193xxx` accessors + result-first `ratings_party_spread` 868 (`2784 B, al=717, mk=290`);
// `!function_193490(variant)` 857 (`2788 B`); `hist1` / `hist2` indexed `for` loops alone 892 / 922 (`fr=0xd4`);
// `function_1934d0` alone, `first` ternary (`cmove`), opening `{ result = false; return result; }`, `type == 5 &&
// machine_count > 0`, chained `NONE` init, and `do/while` inner `0x1931a0` loop all tie 855 (same code); group-loop
// local `total`/`rated`/`sum` accumulators 834 (`2812 B, al=1053, mk=362`, NOT kept: positional only, worsens aligned
// diffs and retail updates `out` arrays directly in memory). Still BLOCKED on top `0x192e60` expansion vs out-of-line
// `0x193300`/`0x631f0`. Body unchanged at 855.
// M3 lane 1 r243 (fast screen with 0x73530, 0x63220, 0x192e60, 0x193300 and 0x1932c0, all MATCH each run; control 855
// at 2796/2828 B, +0x2, aligned 945, masked 365). Forms: the add loop's type-4 flag test as two nested tests 855 (same
// code); the second rating copied ahead of the first in the player loop 856; the add mask cleared ahead of the group
// mask 855; the party count test ahead of the spread test 831 (2792 B, aligned 941, masked 376: retail tests the
// spread first, 0x7e796, then the count, 0x7e7b0, so the drop is positional and the length moves away: NOT kept);
// the group's rated count cleared ahead of its total 855. Still BLOCKED on the link's inline choices (the top
// 0x192e60 a call in retail, the capacity switch and the loop's lookups expanded). Body unchanged.
// F578. Retail uses the same +0x44 area for machine IDs and 16 dword bins. The output pointer
// arrives in EDI at +0x78. Here EBX takes it at +0x7, before EBP is saved. Separate roster and
// capacity tests, then separate bounds, then both pointers first, on the original loop,
// scoped IDs and long bins with session_summary_get_player_value, or also joining the machine
// scan to the result 1235/1095/1076, 1235/1091/1116, 1119/1033/1053. Two booleans before
// or after the null checks 1091/862 or 930/911. All give ret 8 and lose 0x6d4c0 and 0x73530.
// With the scoped arrays and shared player call, lookup for a selected index only. Separate
// roster and variant tests 1035, booleans 905/925, lower bound under upper 1036, both upper
// limits together 820, interval after pointers 888, roster result first 963, accepted roster
// then bounds 968, early pointer exit 917. With separate or final machine scan, upper selector
// 968/855, interval first 964/839, upper bound first 964/880, roster first 820/859, roster
// first with variant_upper_place 970/855. One rejection after the scan with either size test 855.
// On the last roster and selector scan, balance failure clears result 977, early excess exit
// 874, one group check for excess and mask 935 with either branch. Mask exit or type 5 exit
// 855, unrestricted counts first 832 with nested or flat party tests.
// Unconditional lookup with roster first, both pointers first or interval first and a final
// scan 994/998/993, both upper limits and separate scan 961. All lose both callers.
// Using s_session_summary and the XUID guest test on the original loop 855, shared player
// call 986, also scoped IDs and long bins 964. Paired upper limits with direct or selected
// lookup 961/820, direct lookup and roster-first scan 994.
// The 820 has frame 0xb4, ret 4 and 2836 bytes, but calls 0x193300 and expands 0x1931a0 and
// 0x193250. The 832 has the other six retail calls but still expands 0x193250. Both held as
// patches. NOT kept: extra index test, changed test order and array scope, reversed mask
// arms on the 832. The original frame and lookup differences remain.
// M3 lane GB r131 (12 untried compiled fast trials with all 17 matched peers 0x73530, 0x63220, 0x631f0, 0x192e60,
// 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0,
// 0x91e30 and 0x91f00 MATCH throughout, 0 caveats; control 855 at 2796/2828 B, +0x2, fr=0xd0, 835/798 insns, al=1386,
// mk=1142; body unchanged): five separate opening `if (...) { result = false; return result; }` guards 869 (`2780 B`),
// + pointer `machine_users` loop + `if (!balance_teams_by_count)` + early excess return 875 (`2784 B, al=1224`), +
// scoped `machine_ids[16]` + `long histogram[16] = {0}` 910 (`2744 B, fr=0xb0, mk=1123`), + file-local `inline`
// adjusted-rating helper calling `0x192e60` 1034 (`2588 B, fr=0xac, c=7, mk=867`, helper stays out of line) or
// `__forceinline` 1022 (`2600 B, +0x8, exact fr=0xb4, 802/798 insns, mk=961`, top `0x192e60` still expands); chained
// `NONE` init + zero-rated fallback 855 (same code, also 855 reusing `rating` for `adjusted`); `if (!balance)` +
// three explicit tail `return result;` epilogues 861 (`2800 B`); three tail epilogues alone 858 (`2796 B`, same 858
// with 5-case `switch` minimum); scoped `machine_ids[16]` + `memset` `long histogram[16]` + five opening `if`s + three
// epilogues 941 (`2712 B, fr=0xb0, al=1212`); shared `group_count` local across both `long histogram[16]` passes 904
// (`2744 B, fr=0xb0`). Still BLOCKED on the link's cross-TU inline split (`0x192e60` expanded at top while `0x193300`
// and `0x631f0` stay out of line). Body unchanged at 855.
// M3 lane GD r72 (10 untried compiled fast trials with all 18 matched peers 0x6d4c0, 0x73530, 0x63220, 0x631f0,
// 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0,
// 0x1933d0, 0x91e30 and 0x91f00 MATCH throughout, 0 caveats on 0x7e210; control 855 at 2796/2828 B, +0x2, fr=0xd0,
// 835/798 insns; body unchanged): scoped `machine_ids[16]` + two separate scoped `long histogram[16]` blocks cleared
// via `memset` with indexed `count` local 936 (`2716 B, +0x8, exact fr=0xb4, mk=424`); dropping the one-use
// `use_parties` local 841 (`2808 B, mk=458`, NOT kept: moves `use_parties` out of retail's stack byte and gains via
// length padding); all four balance predicate arguments in locals 841 (`2812 B, mk=570`, NOT kept: adds locals and
// worsens masked diffs); a file-local inline five-case switch type-5 predicate 824 (`2828 B, 850/798 insns`, NOT kept:
// one-caller helper staying out of line where retail has `cmp edx, 5`); `if/else if` `add_mask` minimum 875 (`2780 B`);
// early return before `add_mask` 858 (`2796 B`); `result = true` after `memset` 855 (same code); `>` ternary excess 853
// (`2808 B`); group-loop `group` local + identity pointer 855 (same code); combined two-`memset` `long histogram` +
// inline `function_193470` + `if (!balance_teams_by_count)` + `>` excess + early excess return + `ratings_party_limited`
// max 886 (`2756 B, fr=0xb0, mk=384`). Still BLOCKED on the link's cross-TU inline split. Body unchanged at 855.
// M3 lane GA r134 (12 untried compiled fast trials with all 18 matched peers 0x6d4c0, 0x73530, 0x63220, 0x631f0,
// 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0,
// 0x1933d0, 0x91e30 and 0x91f00 MATCH throughout, ret 4, 0 caveats on 0x7e210; control 855 at 2796/2828 B, +0x2,
// fr=0xd0, 835/798 insns, al=791, mk=454; body unchanged): 5 separate opening `if (...) { result = false; return
// result; }` with `long player_count = summary->player_count;` reused for `available` 920 (`2708 B, fr=0xd4, al=709,
// mk=445`, same 920 as `else if` chain or with `result` after `memset` + `adding_group` right after `available`);
// `result` after `memset` + `adding_group` after `available` alone 857 (`2796 B`); adding scoped `machine_ids[16]` +
// group `rating` local before guest test + `memset` `long histogram[16]` indexed loops 957 (`2700 B, +0x8, exact
// fr=0xb4, al=686, mk=427`), + all matched `0x193xxx` helpers + `if (!balance_teams_by_count)` + early excess return
// 937 (`2696 B, +0x8, exact fr=0xb4, al=609, mk=271`), + calling matched `0x63220` 1068 (`2552 B, fr=0xa8, 7 calls`,
// same 1068 with single opening guard); nested `if (result)` outer add_mask guard and inline `switch (variant->type)`
// add_mask minimum tie 855 (same code; + `function_1934b0`/`1934d0`/`1933d0` 859 at `2804 B, al=769, mk=432`); group
// `rating` local + `function_1934b0` inner guard 880 (`2780 B, fr=0xd4, al=754`). Still BLOCKED on the cross-TU inline
// split (`0x192e60` expanded at top while `0x193300` and `0x631f0`/`0x63220` stay out of line). Body unchanged at 855.
// M3 lane 1 r244 (fast screen with 0x631f0, 0x63220, 0x73530, 0x1932c0, 0x193300 and 0x192e60, MATCH each run; control
// 855 at 2796/2828 B, +0x2): adjusted rating seeded from the rating local 855 (same code); team count and size declared
// ahead of the party block 842 (2808 B, a declaration move); first/last declared in the other order 855; rated count
// bumped before the sum 855; party-count test ahead of the spread test 831 (2792 B, statement order, mostly frame-slot
// shifts); the group loop's inner bound read from the summary's player count 841 (2808 B, retail reads the output's
// count at +0xc); those two leads with the early team pair 838; total count bumped first 855; histogram clear ahead of
// first/last 855; adding-group flag declared at the top 843 (2812 B). All gains are order or second-read forms, none
// kept. Still BLOCKED on the cross-TU inline split. Body unchanged at 855.
// M3 lane GB r137 (14 untried compiled fast trials with all 18 matched peers 0x6d4c0, 0x73530, 0x63220, 0x631f0,
// 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0,
// 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, 0 caveats on 0x7e210; control 855 at 2796/2828 B, +0x2, fr=0xd0,
// ret 4; body unchanged): `memset` on `word histogram[16]` 849 (`2780 B`, -6 under bar and shorter; same 849 with
// positive group-average branch + `if`-form excess); unscoped `memset` `long histogram[16]` 906 (`2744 B, fr=0xb0`);
// positive group-average branch and splitting capacity bounds via `result = false` + `else if (type == 5)` both tie
// 855 (same code); `if`-form excess 857; player-loop `identity` pointer 858; `function_1934b0` in `add_mask` +
// `if (!balance)` + `if`-form excess 866 (`2804 B`); nested `if` in `add_mask` loop + `if/else` minimum 875 (`2780 B`);
// true `else` body with type-5 early return 868 (`2780 B, ret 4`), and with `session_summary_get_player_value` +
// scoped `machine_ids` + `memset` `long histogram[16]` + matched `0x193xxx` accessors 1073 (`2548 B, fr=0xa8, ret 4`,
// or 1093 with split capacity bounds: preserves `ret 4` and all 18 peers `MATCH` while `0x63220`/`0x193300` stay calls
// and top `0x192e60` still expands); caching `long state = session->state` at entry flips to `ret 8` (breaking
// `0x6d4c0` 242 and `0x73530` 8) at 858 on HEAD and 1056 on the `0x63220` base. Still BLOCKED on top `0x192e60` inline.
// M3 lane GD r78 (20 untried compiled fast trials + 2 repros across 2 batches with all 18 matched peers 0x6d4c0,
// 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470,
// 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, 0 caveats on 0x7e210; control
// 855 at 2796/2828 B, +0x2, fr=0xd0, ret 4; body unchanged): clean `ret 4` trials (all 18 peers MATCH): testing
// guest bits on `summary->players[i]` 858 (`2796 B`); inline `switch (variant->type)` `add_mask` minimum 839
// (`2828 B, mk=470`, NOT kept: adds a jump table retail does not emit) and with `default: __assume(0)` 855 (same
// code); `while` mask loops tie 855 (same code); scoped `machine_ids` + `memset` `long histogram[16]` with pointer
// loops 906 (`2744 B, fr=0xb0, mk=416`); `while` histogram loops 897 (`word`, `fr=0xd4`) / 953 (scoped `long`,
// `fr=0xb4, +0x8`); `function_1934b0` + `function_1933d0` max + `if (!balance_teams_by_count)` 861 (`2804 B,
// mk=431`); replacing `ratings_*` with matched `function_193440`/`1934d0`/`1933d0`/`1933a0` ONLY in `teams =` and
// the two `balance_teams_*` calls 813 (`2792 B, mk=412`, NOT kept: mixed-subset positional steering; replacing each
// consistently across all sites gives `1933d0` 855 at `mk=356`, `1933a0` 866 at `mk=347`, `1934d0` 855, `193440`
// 865, all three party helpers 861, all four 866 at `mk=319`, all four + `1934b0` + `if (!balance)` 860 at
// `mk=288`, all four + `if (!balance)` + excess early return 869 at `al=1097, mk=313`). `ret 8` trials (breaking
// `0x6d4c0` and `0x73530`): single-exit zero-early-return body 969 (`2944 B`), hand-expanded `0x193300` switch
// 845 (`2844 B`), + hand-expanded `0x631f0` loop 924 (`2908 B`), + retail `0xb4` tail 894 (`2872 B, fr=0xb4, +0x7,
// c=7, mk=343` — top `0x192e60` still expands). Still BLOCKED on top `0x192e60` inline. Body unchanged at 855.
// M3 lane GC r79 (16 untried compiled real fast trials + 1 pragma diag across 2 batches with all 18 matched peers
// 0x6d4c0, 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470,
// 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, 0 caveats on 0x7e210; control 855
// at 2796/2828 B, +0x2, fr=0xd0, ret 4; body unchanged): diagnostic `#pragma auto_inline(off)` around the function
// ties 855 (`2796 B`, same code: LTCG ignores caller-TU `auto_inline(off)` and still expands top `0x192e60`); calling
// `function_192e60` + two-call `function_1931a0` max together inside the player loop 976 (`2644 B, fr=0xd4`); hand-
// expanding `0x631f0` alone flips to `ret 8` (874 at `2876 B`, breaking `0x6d4c0` 242 and `0x73530` 8, top `0x192e60`
// still expands); scoped `machine_ids` + two separate scoped `memset` `long histogram[16]` pointer-cursor blocks 906
// (`2744 B, fr=0xb0`); scoped `machine_ids` + `memset` `word histogram[16]` 849 (`2780 B, fr=0xd0`, -6 under bar and
// shorter); unsigned mask shifts, nested `if` in `group_mask`, and C89 top-of-function declarations all tie 855 (same
// code); result-first fallthrough `ratings_variant_teams` eliminates its 3 jump tables (`976` at `2648 B, fr=0xd4`,
// identical under `static inline` and `static __forceinline`), + result-first party helpers 989 (`2628 B`), + `memset`
// `word histogram` 1001 (`2616 B`), + `add_mask` `function_1934b0`/`1934d0` shape 909 (`2712 B, fr=0xd0`), + `if
// (!balance_teams_by_count)` 917 (`2708 B`), + early opening/excess exits & `sizeof(s_message_identity)` 932 (`2688
// B`). Still BLOCKED on top `0x192e60` cross-TU inlining. Body unchanged at 855.
// M3 lane GA r143 (19 untried compiled fast trials + 1 repro across 2 batches with all 18 matched peers 0x6d4c0,
// 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0,
// 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, 0 caveats on 0x7e210; control 855 at
// 2796/2828 B, +0x2, fr=0xd0, ret 4, al=1351, mk=454; body unchanged): non-const `summary`, flipped capacity bounds,
// file-local inline identity validity/guest helpers, `out->rated_count > 0`, group inner `continue` with positive-arm
// average, nested `group_mask` party `if`, and `memset` ahead of `result = true` all tie 855 (same code); `if
// (!balance_teams_by_count)` alone 861 (`2800 B`); early return ahead of `add_mask` 858 (`2796 B`); plain indexed `for`
// on `word histogram` 902 (`2756 B, fr=0xd4`); dropping `rating` local 919 (`2724 B`); `available` after
// `out->player_count` 922 (`2724 B, fr=0xd4, ret 8`, breaks `0x6d4c0` 242 and `0x73530` 8); HEAD excess ternary with
// early `{ result = false; return result; }` or `return false;` 868 (`2776 B`); single `max_imbalance` local 975
// (`2648 B, fr=0xd4`); direct `out->imbalance > function_193400(variant) && out->imbalance - function_193400(variant) >
// available` gives 834 with `result = false;` (`2792 B`) and 845 with early return (`2776 B, mk=457`; + `if (!balance)`
// + `add_mask` early return 865); NOT kept: drops retail's `xor esi, esi; jmp` excess clamp (0x7ea6c) and shrinks body
// away from retail's 2828 B. Still BLOCKED on top `0x192e60` cross-TU inlining. Body unchanged at 855.
// F606: +0x2 frame and expanded opening lookup remain. Output player list, group record or group
// pointer, input machine list, roster or roster pointer, shared hopper fields all 855. Team record
// pointers in the three selectors 852 (2808 B, gain 3, held as a patch). Type 5 bounds through
// function_193340/193370, spread through function_193400, or all three 926/855/926. Eligibility
// through function_1934d0 for bounds, spread, all limits or all with team calls 880/855/880/977.
// Word request flags, availability bit, guest number field or XOnlineUserGuestNumber all 855.
// Start false, set true and scan on acceptance, then rate on success 968, both lookups as calls
// 968, also max with function_1931a0 918. Two dword histogram clears with that max or the shared
// player call 876/876, also variant_upper_place 976. Capacity result before scan 945, exit before
// or after scan 900/904. Dword clears recover frame 0xb4 at +0x44, but all nine acceptance forms
// give ret 8 and lose 0x6d4c0 and 0x73530.
// M3 lane GB r146 (16 untried compiled fast trials with all 18 matched peers 0x6d4c0, 0x73530, 0x63220, 0x631f0,
// 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0,
// 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, 0 caveats on 0x7e210; control 855 at 2796/2828 B, +0x2, fr=0xd0,
// ret 4; body unchanged): result-first `ratings_party_*` helpers alone 870 (`2772 B, ret 4`), result-first `switch`
// `ratings_variant_teams` alone 976 (`2648 B, fr=0xd4`), both 989 (`2628 B`; + `min_party` & early `available > 0`
// return 989, + `== 3` `add_mask` minimum 1007, + `if (!balance_teams_by_count)` 921, + 5 opening `if`s & early
// excess return 1015, + `memset` `word histogram` 1001); `if`-form player min/max 838 (`2792 B, ret 4`, NOT kept:
// replaces retail's `cmovle`/`cmovg` with branches and shrinks body away from 2828 B); `min_party` local before
// `group_mask` loop 850 (`2808 B`, NOT kept: -5 under bar, one-use local, raises `al`/`mk`); `count - first` in
// second histogram pass, early `return result` in `available > 0` arm alone, `adjusted = out->first[i]`, and
// `total_counts[i]++` ahead of guest check all tie 855 (`2796 B`); summary-first or `memset`-first opening 844 / 843
// (`2812 B, ret 8`, both break `0x6d4c0` 242 and `0x73530` 8). Still BLOCKED on top `0x192e60` cross-TU inlining.
// Body unchanged at 855.
// M3 lane GA r147 (18 untried compiled fast trials across 2 batches with all 18 matched peers 0x6d4c0, 0x73530, 0x63220,
// 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0,
// 0x1933d0, 0x91e30 and 0x91f00 MATCH throughout, ret 4, 0 caveats on 0x7e210; control 855 at 2796/2828 B, +0x2,
// fr=0xd0, al=1309, mk=412; body unchanged): `player_count` local after `!summary` guard 922 (`2724 B, fr=0xd4`); five
// separate opening `if (...) return false;` guards 869 (`2780 B`); `switch`-based party helpers 862 (`2808 B, mk=375`);
// ternary party helpers alone, `else if` party helpers, nested `if (count <= available)` in `add_mask`, `type == 5 ||
// 3 || 4` in `add_mask`, and a file-local force-inline five-case type-5 predicate all tie 855 (`2796 B`, same code);
// type-5-first `ratings_party_limited` + ternary party helpers 846 (`2808 B, mk=427`, NOT kept: flips retail's type-4
// before type-5 order and worsens masked diffs); unscoped `long histogram[16] = {0}` with countdown pointer loops 889
// (`2760 B, fr=0xb0, mk=372`); `teams`/`team_size` set in an `else` arm 843 (`2812 B, al=1433, mk=523`, NOT kept:
// non-retail branch and worsens aligned/masked diffs); a file-local result-first add-mask minimum helper 859 (`2792 B`);
// two-call `0x1931a0` max in player loop 944 (`2708 B, fr=0xd4`); group loop copying `group_identities` before zeroing
// averages first 870 (`2792 B`); excess difference tested `> 0` / `0 >` 851 / 850 (`2808 B`, -4/-5 under bar, emits
// `sub; test`); player loop calling matched `function_192db0` 868 (`2764 B`) or `function_193f50` 855 (`2796 B,
// fr=0xd4, c=10`). Still BLOCKED on top `0x192e60` cross-TU inlining. Body unchanged at 855.
// M3 lane GA r149 (23 untried compiled fast trials across 2 batches with all 18 matched peers 0x6d4c0, 0x73530, 0x63220,
// 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0,
// 0x1933d0, 0x91e30 and 0x91f00 MATCH throughout, ret 4, 0 caveats on 0x7e210; control 855 at 2796/2828 B, +0x2, fr=0xd0,
// 835/798 insns; body unchanged): `ratings_party_*` as `#define` macros 870 (`2788 B`); result-first independent `if`s in
// `ratings_party_minimum`/`maximum`/`spread` 886 (`2740 B`), + `ratings_party_limited` at `add_mask` max 885 (`2744 B`);
// ternary `balance_teams_by_count(...) ? result : false` 853 (`2808 B`, -2 under bar); `balance_teams_by_count(...) &&
// result` 837 (`2816 B`, NOT kept: adds non-retail branch/store where retail at `0x7ea20` clears on false, gains via length
// padding); unified `if (!adding_group)` around excess and `add_mask` 851 (`2776 B`, -4 under bar and shorter), + early
// excess `result = false; return result;` 888 (`2760 B`), + ternary balance 880 (`2776 B`); `summary->machine_count` loop
// bounds 863 (`2796 B`); `group_count` local across group/histogram loops 867 (`2792 B`); `switch (variant->type)` in
// `add_mask` 857 (`2804 B, c=10`) or team blocks 853 (`2796 B`, -2 under bar); `ratings_party_limited` early return 870
// (`2780 B`), result-first `else if` 845 (`2804 B`), result-first independent `if`s 833 (`2828/2828 B`, + `bal && result`
// 842 at `2836 B`, `else if` + `bal && result` 852 at `2800 B`; NOT kept: spills the predicate to a stack byte where retail
// at `0x7e9e2` keeps `xor eax, eax; jmp; mov eax, 1`, gaining via length padding); scoped `machine_ids` + `long histogram`
// `memset` with explicit `h = h + 1` 906 (`2744 B, fr=0xb0`); flipped group-mask spread compares, scoped `machine_ids` +
// `word histogram[16] = {0}`, `>=`/`<=` player extrema ternaries, loop `continue`s in player/group loops, and `count >
// available` `continue` in `add_mask` all tie 855 (`2796 B`). Still BLOCKED on top `0x192e60` cross-TU inlining. Body
// unchanged at 855.
// M3 lane GC r89 (15 genuinely untried compiled fast trials + 2 repros across 2 batches with all 18 matched peers
// 0x6d4c0, 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470,
// 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, 0 caveats on 0x7e210; control 855
// at 2796/2828 B, +0x2, fr=0xd0, ret 4, c=11, al=1351, mk=454; body unchanged): explicit `|` mask stores, `memcpy`
// identity/machine copies on HEAD, `type != 3 && type != 4` first in `add_mask`, inner group `long g = out->groups[j]`,
// and `(words[2] & 3) == 0` all tie 855 (`2796 B`, identical code); ternary `adjusted > lower ? adjusted :
// function_1931a0(...)` 855 (`mk=462`); `function_1934b0(variant)` at `add_mask` alone 863 (`2796 B, mk=433`; with
// `1934d0`/`1933d0` repro 859 at `mk=432`); `else if` 5-then-4 `add_mask` minimum 875 (`2780 B`); `if`-form excess with
// early `{ result = false; return result; }` 870 (`2776 B, al=1089`); opening + excess `{ result = false; return
// result; }` together 868 (`2776 B, al=1081, mk=452`); five opening `if`s with `player_count` used only in the guard
// 869 (`2780 B`); `dword histogram[16]` cleared with `memset` (unscoped or with scoped `machine_ids`) 906 (`2744 B,
// fr=0xb0, mk=416`); computing `spread = last - first` under `if (first != NONE)` outside the `if` 851 (`2808 B`, -4
// under bar and extra branch); `result = result && memcmp(...) != 0` in type-5 scan 819 (`2828 B, ret 8`, breaks
// `0x6d4c0` 242 and `0x73530` 8). Still BLOCKED on top `0x192e60` cross-TU inlining. Body unchanged at 855.
// andrewnakas lane FR (reduced image, control 855): every structural difference is an inline choice. Retail calls 0x192e60
// at the top, expands 0x193300 (the variant_upper_place switch: retail's extra jump table at +0xad) and expands 0x63220 in
// the player loop (with 0x192e60, 0x631f0 and the first 0x1931a0 call inside it); ours expands the top 0x192e60 (second
// 0x1934f0 call), calls 0x193300 and 0x631f0, and has 0x63220 written out. Inliner: top 0x192e60 (cost 65) sits at freq 1.0
// and calls only at <= 0.6; 0x193300 (cost 49) needs >= 0.25 (ours 0.125); 0x63220 (cost 87) needs > 2.23 (ours 0.27: five
// early-return tests halve it). The loop calling 0x63220 with the opening as `result = false; else if (type == 5) {..};
// if (!result) return result;` expands it with retail's nested choices (983); with a `valid` local 0x193300 expands
// (1048); `if (result) { rest }` gives retail's ret 4 and head; `long histogram[16]` + memset gives frame 0xb4 exact. All
// of retail's choices together need the top 0x192e60 site at <= 0.6, which only an always-true test gives (diagnostic
// 815); without it 976. The getter call, an explicit state test and a switch on the state all keep that site at 1.0.
// M3 lane GB r155 (14 untried compiled fast trials + 1 pragma diag with all 18 matched peers 0x6d4c0, 0x73530, 0x63220,
// 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0, 0x1933a0,
// 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, 0 caveats on 0x7e210; control 855 at 2796/2828 B, +0x2, fr=0xd0,
// ret 4, al=1322, mk=1142; body unchanged): `function_1933d0(variant) - 1` alone at `add_mask` max, two explicit
// `return result;` epilogues in `add_mask`, `else { if (available <= 0) return result; out->add_mask = 1; }`, flipped
// `!(type == 5 || 3 || 4)` imbalance `if/else`, countdown pointer `machine_users` loop alone on HEAD, `__forceinline`
// on the four `ratings_party_*` helpers, result-first `ratings_party_minimum` alone, and diagnostic `#pragma
// inline_depth(1)` around the function all tie 855 (`2796 B`, same code except result-first `ratings_party_minimum`
// adds 1 call); `if (function_1934d0(variant)) maximum = function_1933d0(variant) - 1;` alone 852 (`2808 B, al=1314,
// mk=1145`, -3 under keep bar); early `if (!result || adding_group) return result;` 858 (`2796 B`); 2-case `switch`
// (cases 4/5 + default 1) `add_mask` minimum 860 (`2796 B`); result-first `ratings_party_maximum` alone 866 (`2776 B`);
// grouped `case 1: case 2:` / `case 3: case 4: case 5:` in `ratings_variant_teams` 976 (`2648 B, fr=0xd4`); top-level
// `const` params 855 (breaks `0x6d4c0` 240 and `0x73530` 71); testing `if (rating != NONE)` instead of `adjusted !=
// NONE` 841 (`2808 B, al=1322, mk=1142`, NOT kept: moves the NONE test ahead of the player copies where retail at
// `0x7e3ea` tests the value after copying `second[i]`, gaining only via +12 B padding). Still BLOCKED on top `0x192e60`
// cross-TU inlining. Body unchanged at 855.
// M3 lane GD r94 (22 compiled real fast trials + 1 diag across 3 clean batches with all 18 matched peers 0x6d4c0,
// 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470,
// 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, 0 caveats on 0x7e210; control 855
// at 2796/2828 B, +0x2, fr=0xd0, ret 4; body unchanged): five-way `else if` opening + `session_summary_get_player_value`
// + all five matched `0x193xxx` accessors (`193440`/`1933d0`/`1933a0`/`1934b0`/`1934d0`) + scoped `machine_ids` +
// `memset` `long histogram[16]` + retail tail (`if (!balance_teams_by_count)`, early excess `{ result = false; return
// result; }`, `function_1934d0` max) drops to 832 (`2912 B, exact fr=0xb4, +0x7`, held as a patch; without matched
// accessors 860, HEAD tail 925, `word histogram` 909 at `fr=0xd4`, wrapped in `if (result)` 888, + `bool valid` 1057,
// + `for` histogram 1044; without `0x63220` 971; `bool valid` on HEAD 1081), NOT kept: all move `session` off `EAX`
// (`ret 8`) and break matched callers `0x6d4c0` (242) and `0x73530` (8) because top `0x192e60` still expands (diag
// summary-guarded top `0x192e60` gives 967 at `ret 4` in `ECX`, `0x6d4c0` 30, `0x73530` 1). Clean `ret 4` trials (all
// 18 peers MATCH): positive `if (...) { ... } else return false;` or `else result = false;` with `0x63220` + matched
// accessors + scoped `long histogram` + retail tail 1026 / 1002 (`fr=0xa4`, `0x63220` stays a call); matched accessors
// on HEAD 866 (+ positive averages + `function_1934d0` max 857, + retail tail 869, + two-stage opening 866); `add_mask`
// `if` minimum 859; `word histogram` `memset` + `function_1934d0`/`1933d0` max 877; five opening `if`s 869; two-stage
// opening + retail tail 875; scoped `machine_ids` + `word histogram` and two-stage openings tie 855. Still BLOCKED on
// top `0x192e60` cross-TU inlining. Body unchanged at 855.
// M3 lane GA r157 (27 compiled untried fast trials across 3 batches checking all 18 matched peers 0x6d4c0, 0x73530,
// 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0,
// 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, plus plain full-LTCG confirmation across all
// 22 same-file functions, all 18 peers and 4 watch functions all MATCH, 0 lost; control 855 at 2796/2828 B, +0x2,
// fr=0xd0, ret 4, code_mk=928): KEPT 855 -> 830 (-25 pts, 2812/2828 B, fr=0xd0, ret 4, code_mk=732): existing matched
// `function_193440`/`1933d0`/`1933a0`/`1934b0`/`1934d0` (deleting the four duplicate file-local helpers) + `if
// (function_1934d0(variant)) maximum = function_1933d0(variant) - 1;` + `if (!balance_teams_by_count(...)) result =
// false;` + plain indexed `for` histogram loops. Also tried (clean `ret 4`, all 18 peers MATCH): `if (!balance)`
// alone 861; `if (!balance)` + `1934d0` max 852; all five matched accessors + `if (!balance)` + `1934d0` max 850
// (`code_mk=576`), + result-first `ratings_party_spread` 858 (`code_mk=556`), + scoped `machine_ids` & `memset`
// `long histogram[16]` 899 (`fr=0xb0, code_mk=573`), + plain `for` loops (`rf_spread` kept) 838 (`2808 B, code_mk=752`,
// + `word` `memset` 854, + `long` `memset` 883 at `fr=0xb0, code_mk=533`); ablations without `if (!balance)`: accessors
// + `for` loops 900 (`fr=0xd4`), + `1934d0` max 896, + `rf_spread` 895; `rf_spread` alone 867; 2+3 opening split on
// HEAD 855 and on full `0x63220`+accessors+scoped `long` base 1021 (`fr=0xa4`), 5-way `else if` early returns 1035,
// 1-ret+3-else-if 1021, `!summary` early return + 4-else-if 952, single-exit `goto done` 1037, nested `else { if
// (result) }` 1037. `ret 8` trials (all breaking `0x6d4c0` 242 and `0x73530` 8): single-exit `if (result)` on HEAD
// 969, on full `0x63220` base 847 (`2908 B, fr=0xb4, +0x7, al=723, mk=551`), separate `if (result && type == 5)` 950,
// `result` declared first or after `memset` on 5-way `else if` base 932 each (`fr=0xb4`). Remaining blocker: top
// `0x192e60` cross-TU expansion vs out-of-line `0x193300`/`0x631f0`.
// M3 lane GC r98 (26 untried compiled fast trials across 2 batches on the 830 base with all 18 matched peers 0x6d4c0,
// 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0,
// 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, 0 caveats on 0x7e210; control 830 at 2812/2828
// B, +0x2, fr=0xd0, ret 4; body unchanged): calling existing matched `function_1934b0(variant)` in place of `type == 3
// || type == 4` inside `add_mask` ties 830 at `2816/2828 B` and reproduces retail's `0x7eadc..0x7eb35` head (`cmp edx,
// edx`) and tail placement of `else if (available > 0) out->add_mask = 1;`; opening `{ result = false; return result;
// }`, 5-case `switch (variant->type)` minimum, nested `else { if (available > 0) ... }`, positive-first player average,
// early `return result;` in `available > 0`, and nested `if (variant->type != 5)` all tie 830 (`2812`/`2816 B`);
// `function_1934b0` + `>` or `if`-form excess 834 / 836, + result-first spread 849, + existing `function_193490` 853, +
// `for`-loop word histogram clears 910 (`2892 B`), + scoped `machine_ids` & `long histogram[16] = {0}` 874 (`2768 B,
// fr=0xb0, mk=239`); excess early return 843 (with opening `{ result = false; return result; }` + `function_1934b0` 852,
// + result-first spread 859); scoped `machine_ids` + `word`/`long` `memset` 851 / 877 (`fr=0xd0`/`0xb0`); 5 opening
// `if`s or `else if`s with `{ result = false; return result; }` 852 each; `player_count` local 894 (`2756 B, fr=0xd4`);
// calling existing `session_summary_get_player_value` on 830 1023 (`2596 B`, and 885 at `2924 B, exact fr=0xb4, +0x7,
// ret 8` with 5-way `else if` + scoped `long histogram` + `function_1934b0`, breaking callers `0x6d4c0` 242 and `0x73530`
// 8). Still BLOCKED on top `0x192e60` cross-TU expansion. Body unchanged at 830.
// M3 lane 16 r274 (fast screens with 0x6d4c0, 0x73530, 0x192e60 and 0x193300, MATCH each run; control 830 at
// 2812/2828 B, +0x2): the clamp's compare written from the bound's side (`lower >= adjusted`) 830 (same code); the
// group loop's rated test read from the summary's player copy 830 (2816 B); its membership test read from the summary's
// groups 839 (2772 B); both 859; the excess test without its zero clamp (the remaining room is never negative after the
// opening test) 940 (2692 B). Still BLOCKED on the link's inline choice for the top 0x192e60. Body unchanged.
// M3 lane GB r165 (12 untried compiled fast trials on the 830 base with all 18 matched peers 0x6d4c0, 0x73530,
// 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0,
// 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH every run, 0 caveats on 0x7e210; control 830 at 2812/2828 B,
// +0x2, fr=0xd0, ret 4; body unchanged): nested `rating_variant` `if`, `do`-`while` `0x1931a0` scan, chained `else if
// (variant->type == 5)` (`2812 B`), and `function_1934b0(variant)` + 5-case `switch` minimum with default unreachable
// (`2816 B`) all tie 830; reading `out->first[j]` ahead of the guest test in the group loop 832 (`2828/2828 B, fr=0xd4`);
// initializing `adding_group` right after `available` 833 (`2812 B`); inlining `use_parties` at the balance call 834
// (`2812 B`); result-first `ratings_party_spread` alone 838 (`2808 B`); merging both `function_1934b0(variant)` blocks
// 838 (`2812 B`); combined early `adding_group` + group-rating read + `do`-`while` scan + `function_1934b0` in `add_mask`
// 841 (`2832 B, fr=0xd4`); pre-zeroing `out->imbalance` ahead of `if (function_1934b0(variant))` 853 (`2796 B`);
// unscoped `long histogram[16]` cleared twice with `memset` 877 (`2764 B, fr=0xb0`). Still BLOCKED on top `0x192e60`
// cross-TU expansion. Body unchanged at 830.
// M3 lane 1 r255 (reduced-image screens; control 830 at 2812/2828 B, +0x2). Our calls: 0x193300, 0x1932c0, the loop's
// highest-value lookup, 0x1931a0, 0x193250 and two more accessors; retail calls 0x192e60 at the top, 0x1932c0, 0x1931a0
// and 0x193250 and expands 0x193300 and the highest-value lookup. Diagnostics (restored): the top lookup under one
// extra test becomes a call 885 (2724 B) with 0x193300 still a call; a one-pass `for` around the memset (ahead of the
// validity chain) expands 0x193300, 0x1932c0 and 0x193250 (retail expands only 0x193300) 1044 (3036 B) with the top
// still expanded, so later sites sit one step colder than retail's while the top sits one step hotter. Forms: the
// loop's lookup through the existing 0x192e60 933 (2692 B; that call stays out of line, the top stays expanded); the
// adjusted rating started from the rating local 839 (2808 B); the guest exit as `return false` 830 (same code); the
// excess failure as `return false` 843 (2796 B); the validity chain through a file-local inline predicate 1026 (3000 B,
// `ret 8`; the later sites expand, 0x193300 and 0x1932c0 stay calls). Body unchanged.
// M3 lane GA r172 (15 compiled untried fast trials across 2 batches on the 830 base with all 18 matched peers 0x6d4c0,
// 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0,
// 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, 0 caveats on 0x7e210; control 830 at 2812/2828
// B, +0x2, fr=0xd0, ret 4; body unchanged): clean `ret 4` trials (all 18 peers MATCH): 3+1+1 split early returns,
// `count <= available` in the add-mask loop header, and positive `rated_count > 0` with unsigned mask shifts all tie
// 830 (`2812 B`, same code); `if`-form extrema + `function_1934b0(variant)` in `add_mask` 850 (`2800 B`); early `long
// player_count = summary->player_count;` right after `!summary` 894 (`2756 B, fr=0xd4`), + `function_1934b0` &
// pre-read `group_rating` 892 (`2748 B`); calling `function_192e60(variant_index)` at the player-loop top on 830 899
// (`2744 B, fr=0xcc`, top `0x192e60` still expands while the loop call stays out of line). Hotter-loop / merged-opening
// trials (all keep top `0x192e60` expanded and move `session` to `ret 8`, breaking `0x6d4c0` 242 and `0x73530` 8):
// single-exit `if (result)` + direct loop `function_192e60` 998 (`2980 B, fr=0xd4`, expands both `0x192e60` & `0x631f0`);
// 2+3 split single-exit + direct loop `0x192e60` + scoped `long histogram[16]` + `function_1934b0` + result-first
// spread 1111 (`3044 B, fr=0xb4, calls=4`); `bool valid` 3-cheap merge on 830 1044 (`3036 B`) or with loop `0x192e60`
// 992 (`2944 B`, expanding both `0x193300` & `0x1932c0`); one merged early `if (!result) return result;` + scoped
// `long histogram[16]` + `function_1934b0` + result-first spread with direct loop `0x192e60` 891 (`2908 B, fr=0xb4,
// +0x7`) or with `session_summary_get_player_value` 911 (`2892 B, fr=0xb4, +0x7`); `bool ok` 5-check merge + scoped
// `long histogram[16]` with `session_summary_get_player_value` 974 (`2920 B, fr=0xb4`) or on 830 with loop `0x192e60`
// 1026 (`3000 B`). Still BLOCKED on top `0x192e60` cross-TU expansion. Body unchanged at 830.
// M3 lane 1 r260 (fast screen with 0x6d4c0 and 0x73530; control 830 at 2812/2828 B, +0x2). Retail's frame is 13
// scalar dwords plus one 128-byte block at +0x44 that the machine ids and a 16-entry histogram share (cleared twice by
// `rep stosd`). An empty `do {} while (false);` after the top lookup 830 (same code, diagnostic); the output cleared
// right after the top lookup 820 at 2828 B, but the session moves to the stack and the function returns with `ret 8`
// (callers 0x6d4c0 242, 0x73530 8), not kept; the validity chain split three and two 830 (same code); the capacity read
// ahead of the summary 804 at 2840 B, again `ret 8` with both callers broken; the rating read after the identity and
// group copies 830; `bool result = true;` after the clear 830 (same code each). Body unchanged at 830.
// M3 lane AO r18 (reduced-image screens with 0x73530 and 0x63220 MATCH unless given; control 830): the bound tests
// written bound-first 830, `!variant` ahead of the count test 830 (same code each); the capacity read after the clear
// 851 (2772 B); the player loop bounded by the summary's count 841 (2808 B; 0x73530 8); the histogram cleared by
// memset in place of its initialiser 851 (2796 B); the machine scan's exit as `return false` 830. Body unchanged.
// M3 lane AO r20 (reduced-image screens with 0x6d4c0, 0x73530 and 0x63220 MATCH unless given; control 830). Read:
// retail's party scan keeps the spread inside the loop (`cmove` for the first count, then the subtraction) and its
// histogram is a 16-long array cleared with `rep stosd`. Forms: the rated range as two plain ifs 847 (2800 B); the
// adjusted rating copied from the rating already read 839 (2808 B); the rated test on the summary's identity 834; the
// group sums read from the summary's ratings 839 (2772 B); the group membership on the summary's machine index 839
// (2772 B); the two team-size blocks merged into one 838; the rated count stepped ahead of the sum 830 (same code); the
// histogram as `long` alone 877 (2768 B). Re-measured: the spread computed once after the scan under a first-count
// test 782 at 2828 B (not retail's shape: retail computes it in the loop, so not kept). Body unchanged.
// M3 lane 1 r262 (reduced-image screens with 0x6d4c0, 0x73530, 0x63220, 0x631f0, 0x91e30, 0x91f00, the capacity
// helpers' other callers 0x66050, 0x90880, 0x705f0, 0x72330, 0x73360, 0x6e910 and the 34 functions of the accessor
// file, MATCH unless given; control 830 at 2812/2828 B, +0x2, frame 0xd0). Re-measured on today's base: the validity
// test clearing the result with an exit test after it, the type-5 scan, and a second exit test outside the scan's
// block, with the player value through 0x63220: 994 (2948 B; 0x6d4c0 242, 0x73530 8); that with the opening lookup
// under an always-true `if (result)` (diagnostic) 904 (2872 B, frame 0xd4, callers MATCH): six of retail's seven calls
// in place, 0x193300 still called and 0x193250 still expanded; the 0x63220 call alone 1023 (2596 B); the two exit
// tests alone 1002 (2964 B, callers lost). New, in the accessor file: the capacity selection that 0x193300 and
// 0x193250 shared through a forced-inline copy written as one statement macro 830 (same code, all MATCH); 0x193300
// with the selection in its own body and 0x193250 returning it from grouped `case 1: case 3:` labels 830 with
// 0x193250 at 15; 0x193300 with its own body and 0x193250 returning `function_193300(p)` at its shared label 830,
// all MATCH (kept there: the forced-inline copy is gone). On that kept form: the diagnostic lead 904 and the band
// form 994 (0x73530 6), the same call sets; with the macro the lead 903. The helpers' spelling does not move this
// function's three differing choices (opening 0x192e60 and 0x193250 expanded, 0x193300 called). Body unchanged at 830.
// M3 lane 1 r263 (fast screens with 0x6d4c0 and 0x73530, MATCH unless given; control 830 at 2812/2828 B, +0x2).
// Retail expands 0x193300 and calls 0x1932c0 from the same `||` chain at the top, though the two selectors have the
// same shape, and calls 0x192e60 at the top while expanding it in the player loop: inliner calibration, not spelling.
// Forms: the top lookup under a NONE guard 893 (2724 B: 0x192e60 then a call, 0x193300 still a call), with the long
// histogram 959 (2676 B), with the player loop's lookup through 0x192e60 962 (2660 B); the summary read ahead of the
// lookup 823 at 2828 B (the session then arrives on the stack, `ret 8`: 0x6d4c0 242, 0x73530 8; not kept), that with
// the NONE guard 892 (2724 B). Body unchanged at 830.
// M3 lane 1 r264 (fast screens with 0x6d4c0 and 0x73530, MATCH each run; control 830 at 2812/2828 B, +0x2). Kept: the
// adding-group flag assigned directly from the party test (`adding_group = ... && parties > 0 && parties <
// function_193440(variant);`, then `if (adding_group)`) in place of a flag started false and set inside that test,
// 791 at 2808 B (the same 791 with the flag declared at that test). Forms on 830: the variant
// index `long const` 830 (same code); the highest-value lookup on the output's group 854 (2796 B); the group loop
// bounded by the summary's machine count 834, all three group loops 827. On 791: the type-5 scan returning false from
// the loop 835; no `use_parties` local 848 (2812 B); the player loop through 0x63220 972 (2648 B, still a call); the
// team count and size as initialiser ternaries 838 (2828 B); the two mask clears chained 791 (same code).
// M3 lane 16 r289 (fast screen with 0x6d4c0 and 0x73530, MATCH each run; control 791 at 2808/2828 B, +0x2): the machine
// ids declared inside the group loop's body 791; the group loop's inner player scan bounded by the summary's player count
// 833; the rating read after the identity and group copies 791; the adjusted rating's NONE test on the summary's first
// value 791; the histogram fill through a named count 791 (the 791s the same code). Body unchanged.
// M3 lane GA r177 (16 compiled untried fast trials on the 791 base with all 18 matched peers 0x6d4c0, 0x73530,
// 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0,
// 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH every run, 0 caveats on 0x7e210; control 791 at 2808/2828 B,
// +0x2, fr=0xd0, ret 4; body unchanged): a 2-site file-local guest-bit helper ties 791 (2808 B, same code); excess
// early return `{ result = false; return result; }` 799 (2796 B); result-first `ratings_party_spread` 837 (2808 B);
// existing matched `function_1934b0(variant)` in `add_mask` 848 (2816 B), + result-first `ratings_party_spread` 848
// (2800 B), + 2-site guest-bit helper 848 (2816 B), + 5-case `switch` minimum 848 (2816 B), + local `bool adding_group
// = false;` right after the mask clears 839 (2816 B), + guest-bit helper & pre-read group rating 845 (2832 B, fr=0xd4),
// + flipped excess ternary & positive-first player average 847 (2816 B); two-call `function_1931a0` max ternary in
// place of the hand-written scan 861 (2760 B, both calls stay out of line); scoped `machine_ids` + `long histogram[16]
// = {0}` 885 (2760 B, fr=0xb0), + `memset` or two scoped `long` histograms 889 each (2760 B, fr=0xb0), +
// `function_1934b0` in `add_mask` 885 (2768 B, fr=0xb0), + result-first `ratings_party_spread` 888 (2756 B, fr=0xb0).
// Every upstream form shifts the tail out of 791's coincidental `add_mask` alignment while top 0x192e60 still expands
// and 0x193300/0x631f0 stay calls. Body unchanged at 791.
// M3 lane GB r182 (14 compiled untried fast trials on the 791 base with all 18 matched peers 0x6d4c0, 0x73530,
// 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0,
// 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH every run, 0 caveats on 0x7e210; control 791 at 2808/2828 B,
// +0x2, ret 4, al=629, mk=289; body unchanged): `do`-`while` lower scan matching `function_1931a0`, early `return
// result;` in `available > 0`, opening `{ result = false; return result; }`, and nested `if (variant->type != 5)` in
// `add_mask` all tie 791 (`2808 B`, same code); excess `return false;` 799 (`2796 B, al=627, mk=287`); pre-read group
// player rating before the guest check 832 (`2828 B`); `switch`-based `ratings_party_spread` 837 (`2828 B`); merged
// single `if (function_1934b0(variant))` team/balance block 838 (`2812 B`); `if`-form excess 843 (`2808 B`); existing
// `function_193f50()` in player loop 844 (`2808 B`); existing `function_192db0` 852 (`2764 B`); `!function_193490` in
// `add_mask` 855 (`2796 B`); `memset` on `word histogram[16]` 866 (`2792 B`); existing `function_192e60` in player
// loop 904 (`2744 B`). Top `0x192e60` still expands and `0x193300`/`0x631f0` stay calls throughout. Body unchanged at
// 791.
// M3 lane GA r186 (12 untried compiled fast trials on the 791 base with all 18 matched peers 0x6d4c0, 0x73530, 0x63220,
// 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0, 0x1934d0,
// 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH every run, 0 caveats on 0x7e210; control 791 at 2808/2828 B, +0x2;
// body unchanged): ternary `first` with `count - first` spread, positive-first player average `if`, nested
// `if (count <= available)` around `balance_teams_can_add`, inlined `excess` expression, and 5-case `switch` minimum
// all tie 791 (`2808 B`, same code); `else if (available > 0)` fallback mask ties 791 (`2812 B`); five separate opening
// failure `if`s (`return false` or `{ result = false; return result; }`) 863 (`2796 B`); `adjusted = rating` 864
// (`2792 B`); `if`-statement player min/max 867 (`2792 B`); unscoped `long histogram[16] = {0}` 885 (`2760 B`) and
// `memset` 889 (`2760 B`). Body unchanged at 791.
// M3 lane GA r189 (16 untried compiled fast trials across 2 batches on the 791 base with all 18 matched peers 0x6d4c0,
// 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470, 0x1934b0,
// 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH every run, 0 caveats on 0x7e210; control 791 at 2808/2828 B,
// +0x2, fr=0xd0, ret 4; body unchanged): initializing `bool adding_group = false` after `available`, `else if`
// `ratings_party_spread` with typed `long field_610`, chained `out->average = out->minimum = out->maximum = NONE`,
// unsigned `1u` mask shifts, flipped player extrema ternaries, and split `!summary` + `else if` opening all tie 791
// (`2808 B`, same code); positive-first excess ternary and ternary `add_mask` `maximum` 797 each (`2808 B`);
// pre-zeroed `out->imbalance` 826 (`2788 B, fr=0xcc`); 2-use `group_count` local 851 (`2808 B`); `variant->type == 2`
// first in `add_mask` 858 (`2796 B`, + excess early return 871 at `2780 B`); 1-call 2-use `function_1931a0` floor local
// 859 (`2760 B, fr=0xcc`); `function_1934b0(variant)` + `if/else if` minimum in `add_mask` 860 (`2796 B`); nesting
// `add_mask` inside `if (!adding_group)` 872 (`2784 B`); `player_count` local after `!summary` 874 (`2776 B`). Body
// unchanged at 791.
// M3 lane GA r192 (17 valid untried compiled fast trials across 2 batches on the 791 base with all 18 matched peers
// 0x6d4c0, 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470,
// 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH every run, 0 caveats on 0x7e210; control 791 at
// 2808/2828 B, +0x2, fr=0xd0, ret 4; body unchanged): `{ result = false; return result; }` on excess alone or on both
// opening and excess 799 (`2796 B, fr=0xd0`); `bool adding_group = false` set inside `if` 830 (`2812 B`); group loop
// bounded by `summary->machine_count` 834 (`2808 B`); result-first `ratings_party_spread` 837 (`2808 B`); player loop
// bounded by `summary->player_count` 843 (`2808 B`); inline `function_193470(variant)` in `balance_teams_by_count`
// 848 (`2812 B`); `function_1934b0(variant)` in `add_mask` keeping ternary minimum 848 (`2816 B`); both histogram
// loops bounded by `summary->machine_count` 850 (`2808 B`); `if/else if` `add_mask` minimum 865 (`2792 B`); scoped
// `machine_ids` with `long histogram[16]` zero-init / `memset` 885 / 889 (`2760 B, fr=0xb0`, overlapping `machine_ids`
// and cutting the frame by `0x20`), scoped `long histogram[16]` alone 887 (`2760 B, fr=0xb0`), combined with
// `adding_group` in `if` + `{ result = false; return result; }` 887 (`2748 B, fr=0xb0`); calling existing matched
// `session_summary_get_player_value` (`0x63220`) alone 972 (`2648 B, fr=0xc4`, stays out of line), with `long
// histogram[16]` 972 (`2648 B, fr=0xa4`), combined 1085 (`2536 B, fr=0xa8`). Body unchanged at 791.
// F663. Still 0xd0 vs 0xb4 at +2. The opening lookup expands and the upper capacity and group
// maximum stay calls. The machine search at 0x63280 alone or in the rejection test 939/939,
// with the shared player value 1086. Separate roster and bounds with both calls 1041 gives seven
// calls but keeps the search and player calls. Retail compares all entries even after a hit.
// Full scan after successive roster and interval results 1130, with the shared player value 1066.
// With dword bins 997, also using the team predicate in the last count loop 1001. Single return
// 997/1001 too. These get both clears at +0x44 but ret 8 loses 0x6d4c0 and 0x73530.
// Available slots on the successful roster arm 1027, with the shared player value 845. The latter
// keeps both callers but subtracts before the bounds. One rejection after the scan 1044, also
// dword bins 1003, also the team predicate 1002. Starting false, accepting a roster that fits and
// carrying the count to the subtraction after the scan 1054, with the player call 852, also the team
// predicate 921. With the player call, one rejection and dword bins 1015. NOT kept, none lowers 791.
// M3 lane GB r196 (22 untried compiled fast trials across 2 batches on the 791 base with all 18 matched peers
// 0x6d4c0, 0x73530, 0x63220, 0x631f0, 0x192e60, 0x193300, 0x1932c0, 0x1931a0, 0x193250, 0x193400, 0x193440, 0x193470,
// 0x1934b0, 0x1934d0, 0x1933a0, 0x1933d0, 0x91e30 and 0x91f00 MATCH unless noted, 0 caveats on 0x7e210; control 791
// at 2808/2828 B, +0x2, fr=0xd0, ret 4; body unchanged): a two-check opening `result` merge (`!summary ||
// summary->player_count > capacity` setting `result = false`, then checking `!result || !variant || ...`) hits the
// exact inliner boundary where `0x193300` expands and `0x1932c0` stays a call: paired with existing
// `session_summary_get_player_value` (`0x63220`) it keeps `ret 4` and all 18 peers `MATCH` at 840 (`2796 B, fr=0xc4,
// c=5, jt=9`), + `function_1934b0` in `add_mask` 929 (`2696 B, c=6, exact jt=7`), + result-first `ratings_party_spread`
// 932 (`2692 B`), + scoped `machine_ids` & `memset` `long histogram[16]` 942 (`2692 B, fr=0xa4`), + outer `if (!result)
// return result;` after the type-5 scan 928 (`2700 B, c=6, jt=7`); a one-check `!summary` merge ties 791 (`2808 B`,
// same code). On the hand-written player loop, the two-check merge (via `result`, a bool local, or `!summary` early
// return + mid merge) expands `0x193300` while keeping `0x1932c0` called but flips `session` to `ret 8` (breaking
// `0x6d4c0` 242 and `0x73530` 8): alone 1039 (`2984 B, jt=9`), + `function_1934b0` (with `return false` or `{ result =
// false; return result; }`) 904 (`2884 B, exact jt=7`), + result-first spread 881 (`2868 B`), + scoped `long histogram`
// 853 (`2836 B, fr=0xb0, jt=7`), + loop `function_192e60` 945 (`2908 B, jt=9`) / 874 (`2788 B, fr=0xb0, jt=7`);
// two-check no-early-return + `0x63220` + `1934b0` + scoped `long histogram` expands both `0x193300` and `0x63220`
// (while `0x1932c0` stays a call) at 1012 (`2976 B, exact fr=0xb4, +0x7, ret 8`); three-check `else if` expands both
// `0x193300` and `0x1932c0` (`1067` at `3004 B`, with `0x63220` `818` at `2828 B`, `jt=10, ret 8`). Clean `ret 4`
// trials on `791`: positive-first group average and `0x1932c0` tested before `0x193300` tie 791 (`2808 B`),
// `variant->type == 3 ? 1 : ...` minimum 862 (`2792 B`), `max_imbalance` local 889 (`2756 B`). Body unchanged at 791.
// M3 lane 15 r251 (fast screens with 0x73530, 0x6d4c0, 0x63220, 0x192e60, 0x193300, 0x1932c0 and 0x631f0, MATCH
// unless given; control 791 at 2808/2828 B, +0x2; body unchanged). All diagnostics, restored. Retail's first exit
// stores the result and reloads it ahead of its own copy of the epilogue, so its early exits jump to the one closing
// `return result`. The caller's bulk does not decide the top lookup: 60 dead `result = true;` statements 791 and an
// `if (0)` block of 40 calls 791 (same code each); 30 live statements each calling 0x193400 3244 (4652 B) and four
// more copies of the player loop at the end 3181 (4648 B) both leave the top expanded. Position does decide the
// later sites: one copy of the player loop at the end of the body expands its own 0x631f0 and 0x1931a0 while the
// original loop still calls them (1359, 3236 B); one copy right after or right ahead of the original loop leaves
// both loops' calls in place and expands the late 0x193250 (1342, 3208 B each). So each loop a site follows raises
// that site's inline rank, as each early return lowers it, and nothing ahead of the top lookup is there to lower
// its rank. The top lookup with the index getter nested in its argument and the index read again after it 804
// (2840 B, top still expanded). In the getter's file: 0x5b060 with two returns, with the reversed test, or as one
// conditional expression 790 each (0x5b060 itself lost, top still expanded). In the lookup's file: 0x192e60 through
// the real 0x192db0 and 0x193f50 in place of the file-local inline helpers 791 (same code everywhere), with a
// one-line element helper as well 791.
// @retail 0x7e210
bool function_7e210(c_class_58d20 *session, s_matchmaking_ratings *out)
{
	long variant_index = session->get_value_49c8();
	s_surface_description *variant = function_192e60(variant_index);
	const s_ratings_summary *summary = (const s_ratings_summary *)(session->state > 2 && session->state <= 8 && session->flag49fd ? session->data4a00 : NULL);
	long capacity = network_session_get_maximum_players(session);
	bool result = true;
	memset(out, 0, sizeof(*out));
	if (!summary || summary->player_count > capacity || !variant ||
		capacity > function_193300(variant) || capacity < function_1932c0(variant))
		return false;
	if (variant->type == 5)
	{
		for (long i = 0; i < summary->machine_count; i++)
			if (!memcmp(&summary->machine_users[i], g_440070, 12)) result = false;
		if (!result) return result;
	}
	long available = capacity - summary->player_count;
	out->maximum = NONE;
	out->minimum = NONE;
	out->average = NONE;
	out->player_count = summary->player_count;
	out->rated_count = 0;
	out->maximum = 0;
	out->minimum = 127;
	out->average = 0;
	bool adding_group;
	for (long i = 0; i < out->player_count; i++)
	{
		long rating = summary->first[i];
		out->identities[i] = summary->players[i];
		out->groups[i] = summary->groups[i];
		out->first[i] = rating;
		out->second[i] = summary->second[i];
		long adjusted = summary->first[i];
		if (adjusted != NONE)
		{
			s_surface_description *rating_variant = NULL;
			if (variant_index >= 0 && variant_index < 16 && g_47d8f4.count && (g_47d8f4.flags & 2) &&
				function_1934f0(&g_551ae8[variant_index])) rating_variant = &g_551ae8[variant_index];
			if (variant_index)
			{
				long highest = session_summary_get_machine_highest_value((s_session_summary *)summary, summary->groups[i]);
				if (highest != NONE)
				{
					long lower = highest;
					while (lower > 0 && rating_variant->field_51c[lower - 1] >= highest) lower--;
					if (adjusted <= lower) adjusted = function_1931a0(highest, rating_variant);
				}
			}
		}
		out->adjusted[i] = adjusted;
		if (!(out->identities[i].words[2] & 3))
		{
			out->maximum = out->maximum > rating ? out->maximum : rating;
			out->minimum = out->minimum > rating ? rating : out->minimum;
			out->average += rating;
			out->rated_count++;
		}
	}
	if (!out->rated_count)
	{
		out->maximum = NONE;
		out->minimum = NONE;
		out->average = NONE;
	}
	else out->average /= out->rated_count;
	out->group_count = summary->machine_count;
	s_session_id machine_ids[16];
	for (long i = 0; i < out->group_count; i++)
	{
		machine_ids[i] = summary->machine_ids[i];
		out->total_counts[i] = 0;
		out->rated_counts[i] = 0;
		out->averages[i] = 0;
		out->group_identities[i] = summary->machine_users[i];
		for (long j = 0; j < out->player_count; j++)
		{
			if (out->groups[j] == i)
			{
				if (!(out->identities[j].words[2] & 3))
				{
					out->averages[i] += out->first[j];
					out->rated_counts[i]++;
				}
				out->total_counts[i]++;
			}
		}
		// retail tests the array's address here (0x7e5ff-0x7e607: lea, test), so the division below always runs
		if (!out->rated_counts) out->averages[i] = NONE;
		else out->averages[i] /= out->rated_counts[i];
	}
	word histogram[16] = {0};
	for (long i = 0; i < out->group_count; i++)
		histogram[out->total_counts[i] - 1]++;
	long last = NONE;
	long first = NONE;
	memset(histogram, 0, sizeof(histogram));
	long spread = 0;
	long parties = 0;
	if (function_1934d0(variant))
	{
		for (long i = 0; i < out->group_count; i++)
		{
			long count = out->total_counts[i];
			if (count >= function_1933d0(variant) && count <= function_1933a0(variant))
			{
				histogram[count - 1]++;
				parties++;
				if (first == NONE) first = count;
				last = count;
				spread = last - first;
			}
		}
		if (spread > ratings_party_spread(variant)) result = false;
		if (parties > function_193440(variant)) result = false;
	}
	out->group_mask = 0;
	out->add_mask = 0;
	adding_group = function_1934d0(variant) && parties > 0 && parties < function_193440(variant);
	if (adding_group)
	{
		for (long count = function_1933d0(variant); count <= function_1933a0(variant); count++)
			if (last - count <= ratings_party_spread(variant) && count - first <= ratings_party_spread(variant))
				out->group_mask |= 1 << (count - 1);
		out->add_mask = out->group_mask;
	}
	long teams = NONE;
	long team_size = NONE;
	if (function_1934b0(variant))
	{
		teams = function_193440(variant);
		team_size = capacity / teams;
	}
	if (function_1934b0(variant))
	{
		bool use_parties = function_193470(variant);
		if (!balance_teams_by_count(out->player_count, out->groups, teams, team_size,
			function_1934d0(variant), function_1933d0(variant), function_1933a0(variant), use_parties, &out->imbalance))
			result = false;
	}
	else out->imbalance = 0;
	if (!adding_group)
	{
		long excess = out->imbalance <= function_193400(variant) ? 0 : out->imbalance - function_193400(variant);
		if (excess > available) result = false;
	}
	if (result && !adding_group && variant->type != 5)
	{
		if (function_193470(variant))
		{
			if (variant->type == 3 || variant->type == 4)
			{
				long minimum = variant->type > 3 ? (variant->type != 4 ? variant->height : variant->field_5fc) : 1;
				long maximum = function_193250(variant);
				if (function_1934d0(variant)) maximum = function_1933d0(variant) - 1;
				for (long count = minimum; count <= maximum; count++)
				{
					if (count <= available && balance_teams_can_add(count, teams, team_size,
						function_1934d0(variant), function_1933d0(variant), function_1933a0(variant), true, function_193400(variant), out->player_count, out->groups))
						out->add_mask |= 1 << (count - 1);
				}
			}
			else if (available > 0) out->add_mask = 1;
		}
		else out->add_mask = (1 << available) - 1;
	}
	return result;
}
