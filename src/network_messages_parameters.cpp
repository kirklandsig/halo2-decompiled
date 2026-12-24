// @flags /O2 /Gr
/* NETWORK_MESSAGES_PARAMETERS.CPP: the session parameters message codecs
   (parameters-update, parameters-request, countdown-timer,
   mode-acknowledge), the registration of their message types, and the codec
   of the part both parameters messages share (0xb2330, 0xb23d0). A decoder
   returns whether the message it read is valid.

   s_message_parameters_update (the encoder's view) and s_message_parameters_update_received (the
   decoder's) are the same parameters-update message, field for field; they
   are not merged into one structure yet */

#include "base_definitions.h"
#include "bitstream.h"
#include "bitstream_vectors.h"
#include "network_message_types.h"
#include <string.h>

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* every message starts with a 64 bit header */
struct s_message_header
{
	byte data[8];
};

/* one of the sixteen entries of the parameters-update message at 0x624, 0xe4 bytes */
struct s_message_parameters_update_player
{
	bool present;
	bool flag;
	short count0;
	long count1;
	byte address[6];
	byte key[12];
	byte unknown1a[2];
	byte data[0xc8];
};

struct s_message_parameters_update
{
	byte nonce[8];
	dword value08;
	long value0c;
	bool has_a;
	bool a_flag;
	byte unknown12[2];
	dword a_count;
	dword a_value;
	bool has_b;
	byte unknown1d[3];
	dword b_value;
	bool has_c;
	byte unknown25[3];
	dword c_value;
	bool has_e;
	byte unknown2d[3];
	long e_value0;
	long e_value1;
	bool has_d;
	bool has_d2;
	byte d_data[8];
	bool has_f;
	byte unknown43;
	dword f_value;
	bool has_g;
	bool g_flag;
	bool has_h;
	byte unknown4b;
	long h_value;
	bool has_i;
	bool i_flag;
	bool has_j;
	byte unknown53;
	dword j_type;
	dword j_value0;
	dword j_value1;
	dword j_value2;
	dword j_value3;
	dword j_value4;
	dword j_value5;
	bool has_k;
	byte unknown71[3];
	dword k_value;
	bool has_l;
	bool has_l2;
	byte unknown7a[6];
	byte l_data[8];
	bool has_m;
	bool has_m2;
	byte unknown8a[2];
	byte m_data[0x308];
	bool has_n;
	byte unknown395[3];
	dword n_value0;
	dword n_value1;
	byte name[128];
	bool has_o;
	byte unknown421[7];
	byte o_data[8];
	bool has_p;
	byte unknown431[3];
	dword p_value;
	bool has_q;
	byte unknown439[3];
	dword q_value;
	bool has_r;
	byte unknown441[3];
	byte r_data[0x130];
	bool has_s;
	byte unknown575;
	word words[32];
	bool has_t;
	bool has_t2;
	dword t_mask;
	byte t_data[16][6];
	byte unknown61c[8];
	s_message_parameters_update_player entries[16];
	bool has_u;
	bool has_u2;
	bool has_v;
	byte unknown1467;
	short v_value;
	bool has_w;
	bool has_w2;
	dword w_value;
	dword w_type;
	dword w_value2;
	byte w_data[12];
	bool has_x;
	bool has_x2;
	byte unknown1486[2];
	s_parameters_part x_data;
	bool has_y;
	byte unknown14cd[3];
	dword y_value;
};

// Writes a parameters update message to a bit stream, each field only when its flag is set.
// @retail 0x000af890
void __stdcall message_parameters_update_encode(s_bitstream *stream, long size, s_message_parameters_update *message)
{
	long i;

	bitstream_write_buffer(stream, message->nonce, 64);
	bitstream_write_number(stream, message->value08, 32);
	if (message->value0c == NONE)
	{
		stream_write_bit(stream, true);
	}
	else
	{
		stream_write_bit(stream, false);
		bitstream_write_number(stream, message->value0c, 32);
	}

	stream_write_bit(stream, message->has_a);
	if (message->has_a)
	{
		stream_write_bit(stream, message->a_flag);
		bitstream_write_number(stream, message->a_value, 32);
		stream_write_checked(stream, message->a_count, 5);
	}

	stream_write_bit(stream, message->has_b);
	if (message->has_b)
	{
		stream_write_checked(stream, message->b_value, 4);
	}

	stream_write_bit(stream, message->has_c);
	if (message->has_c)
	{
		stream_write_checked(stream, message->c_value, 2);
	}

	stream_write_bit(stream, message->has_d);
	if (message->has_d)
	{
		stream_write_bit(stream, message->has_d2);
		if (message->has_d2)
			bitstream_write_buffer(stream, message->d_data, 64);
	}

	stream_write_bit(stream, message->has_e);
	if (message->has_e)
	{
		stream_write_checked(stream, message->e_value0 - 1, 4);
		stream_write_checked(stream, message->e_value1 - 1, 4);
	}

	stream_write_bit(stream, message->has_f);
	if (message->has_f)
		stream_write_checked(stream, message->f_value, 2);

	stream_write_bit(stream, message->has_g);
	if (message->has_g)
		stream_write_bit(stream, message->g_flag);

	stream_write_bit(stream, message->has_h);
	if (message->has_h)
		stream_write_checked(stream, message->h_value + 1, 5);

	stream_write_bit(stream, message->has_i);
	if (message->has_i)
		stream_write_bit(stream, message->i_flag);

	stream_write_bit(stream, message->has_j);
	if (message->has_j)
	{
		stream_write_checked(stream, message->j_type, 3);
		dword kind = message->j_type;
		if (kind == 1)
		{
			stream_write_checked(stream, message->j_value0, 4);
			stream_write_checked(stream, message->j_value1, 4);
			stream_write_checked(stream, message->j_value2, 6);
			stream_write_checked(stream, message->j_value3, 10);
		}
		if (kind == 2)
			stream_write_checked(stream, message->j_value4, 10);
		if (kind == 3)
			stream_write_checked(stream, message->j_value5, 10);
	}

	stream_write_bit(stream, message->has_k);
	if (message->has_k)
		stream_write_checked(stream, message->k_value, 5);

	stream_write_bit(stream, message->has_m);
	if (message->has_m)
	{
		stream_write_bit(stream, message->has_m2);
		if (message->has_m2)
			session_summary_encode(message->m_data, stream);
	}

	stream_write_bit(stream, message->has_l);
	if (message->has_l)
	{
		stream_write_bit(stream, message->has_l2);
		if (message->has_l2)
			bitstream_write_buffer(stream, message->l_data, 64);
	}

	stream_write_bit(stream, message->has_n);
	if (message->has_n)
	{
		bitstream_write_number(stream, message->n_value0, 32);
		bitstream_write_number(stream, message->n_value1, 32);
		i = 0;
		do
		{
			byte character = message->name[i];
			bitstream_write_number(stream, character, 8);
			if (!character)
				break;
			i++;
		} while (i < 128);
	}

	stream_write_bit(stream, message->has_o);
	if (message->has_o)
		bitstream_write_buffer(stream, message->o_data, 64);

	stream_write_bit(stream, message->has_p);
	if (message->has_p)
		bitstream_write_number(stream, message->p_value, 32);

	stream_write_bit(stream, message->has_q);
	if (message->has_q)
		stream_write_checked(stream, message->q_value, 2);

	stream_write_bit(stream, message->has_r);
	if (message->has_r)
		game_variant_encode(stream, message->r_data);

	stream_write_bit(stream, message->has_s);
	if (message->has_s)
	{
		for (i = 0; i < 32; i++)
		{
			word value = message->words[i];
			bitstream_write_number(stream, value, 16);
			if (!value)
				break;
		}
	}

	stream_write_bit(stream, message->has_t);
	if (message->has_t)
	{
		stream_write_bit(stream, message->has_t2);
		if (message->has_t2)
		{
			stream_write_checked(stream, message->t_mask, 16);
			for (i = 0; i < 16; i++)
			{
				if (message->t_mask & (1 << i))
					bitstream_write_buffer(stream, message->t_data[i], 48);
			}

			for (i = 0; i < 16; i++)
			{
				s_message_parameters_update_player *entry = &message->entries[i];
				stream_write_bit(stream, entry->present);
				if (entry->present)
				{
					stream_write_bit(stream, entry->flag);
					if (!entry->flag)
					{
						bitstream_write_buffer(stream, entry->address, 48);
						stream_write_checked(stream, entry->count0, 2);
						stream_write_checked(stream, entry->count1, 2);
					}
					bitstream_write_buffer(stream, entry->key, 96);
					player_properties_encode(stream, entry->data);
				}
			}
		}
	}

	stream_write_bit(stream, message->has_u);
	if (message->has_u)
		stream_write_bit(stream, message->has_u2);

	stream_write_bit(stream, message->has_v);
	if (message->has_v)
		stream_write_checked(stream, message->v_value + 1, 3);

	stream_write_bit(stream, message->has_w);
	if (message->has_w)
	{
		stream_write_bit(stream, message->has_w2);
		stream_write_checked(stream, message->w_value, 12);
		stream_write_checked(stream, message->w_type, 2);
		if (message->w_type == 1 || message->w_type == 2)
			stream_write_checked(stream, message->w_value2, 12);
		if (message->w_type == 1)
			bitstream_write_buffer(stream, message->w_data, 96);
	}

	stream_write_bit(stream, message->has_x);
	if (message->has_x)
	{
		stream_write_bit(stream, message->has_x2);
		if (message->has_x2)
			session_destination_encode(&message->x_data, stream);
	}

	stream_write_bit(stream, message->has_y);
	if (message->has_y)
		stream_write_checked(stream, message->y_value + 1, 5);
}

/* the decoder's view of the same entries */
struct s_message_parameters_received_player
{
	bool flag0;
	bool flag1;
	short value1;
	dword value2;
	byte address[6];
	byte unknown0e[12];
	byte unknown1a[2];
	byte unknown1c[0xc8];
};

struct s_message_parameters_update_received
{
	s_message_header header;
	long value1;
	long value2;
	bool flag10;
	bool flag11;
	byte unknown12[2];
	long value14;
	long value18;
	bool flag1c;
	byte unknown1d[3];
	long value20;
	bool flag24;
	byte unknown25[3];
	long value28;
	bool flag2c;
	byte unknown2d[3];
	long value30;
	long value34;
	bool flag38;
	bool flag39;
	byte data3a[8];
	bool flag42;
	byte unknown43;
	long value44;
	bool flag48;
	bool flag49;
	bool flag4a;
	byte unknown4b;
	long value4c;
	bool flag50;
	bool flag51;
	bool flag52;
	byte unknown53;
	long value54;
	long value58;
	long value5c;
	long value60;
	long value64;
	long value68;
	long value6c;
	bool flag70;
	byte unknown71[3];
	long value74;
	bool flag78;
	bool flag79;
	byte unknown7a[6];
	byte data80[8];
	bool flag88;
	bool flag89;
	byte unknown8a[2];
	byte data8c[0x308];
	bool flag394;
	byte unknown395[3];
	long value398;
	long value39c;
	byte string[0x80];
	bool flag420;
	byte unknown421[7];
	byte data428[8];
	bool flag430;
	byte unknown431[3];
	long value434;
	bool flag438;
	byte unknown439[3];
	long value43c;
	bool flag440;
	byte unknown441[3];
	byte data444[0x130];
	bool flag574;
	byte unknown575;
	word words[32];
	bool flag5b6;
	bool flag5b7;
	dword mask;
	byte addresses[16][6];
	byte unknown61c[8];
	s_message_parameters_received_player entries[16];
	bool flag1464;
	bool flag1465;
	bool flag1466;
	byte unknown1467;
	short value1468;
	bool flag146a;
	bool flag146b;
	long value146c;
	long value1470;
	long value1474;
	byte data1478[12];
	bool flag1484;
	bool flag1485;
	byte unknown1486[2];
	s_parameters_part data1488;
	bool flag14cc;
	byte unknown14cd[3];
	long value14d0;
};

// Reads a parameters update message and tells whether all its fields are in range and its players differ.
// @retail 0xb0900
bool __stdcall message_parameters_update_decode(s_bitstream *stream, long unused, s_message_parameters_update_received *message)
{
	bool valid = true;
	bitstream_read_buffer(stream, message, 0x40);
	message->value1 = bitstream_read_number(stream, 0x20);
	if (bitstream_read_flag(stream))
		message->value2 = NONE;
	else
		message->value2 = bitstream_read_number(stream, 0x20);
	message->flag10 = bitstream_read_flag(stream);
	if (message->flag10)
	{
		message->flag11 = bitstream_read_flag(stream);
		message->value18 = bitstream_read_number(stream, 0x20);
		message->value14 = bitstream_read_number(stream, 5);
	}
	message->flag1c = bitstream_read_flag(stream);
	if (message->flag1c)
		message->value20 = bitstream_read_number(stream, 4);
	message->flag24 = bitstream_read_flag(stream);
	if (message->flag24)
		message->value28 = bitstream_read_number(stream, 2);
	message->flag38 = bitstream_read_flag(stream);
	if (message->flag38)
	{
		message->flag39 = bitstream_read_flag(stream);
		if (message->flag39)
			bitstream_read_buffer(stream, message->data3a, 0x40);
	}
	message->flag2c = bitstream_read_flag(stream);
	if (message->flag2c)
	{
		message->value30 = bitstream_read_number(stream, 4) + 1;
		message->value34 = bitstream_read_number(stream, 4) + 1;
	}
	message->flag42 = bitstream_read_flag(stream);
	if (message->flag42)
		message->value44 = bitstream_read_number(stream, 2);
	message->flag48 = bitstream_read_flag(stream);
	if (message->flag48)
		message->flag49 = bitstream_read_flag(stream);
	message->flag4a = bitstream_read_flag(stream);
	if (message->flag4a)
		message->value4c = bitstream_read_number(stream, 5) - 1;
	message->flag50 = bitstream_read_flag(stream);
	if (message->flag50)
		message->flag51 = bitstream_read_flag(stream);
	message->flag52 = bitstream_read_flag(stream);
	if (message->flag52)
	{
		message->value54 = bitstream_read_number(stream, 3);
		if (message->value54 == 1)
		{
			message->value58 = bitstream_read_number(stream, 4);
			message->value5c = bitstream_read_number(stream, 4);
			message->value60 = bitstream_read_number(stream, 6);
			message->value64 = bitstream_read_number(stream, 10);
		}
		else if (message->value54 == 2)
			message->value68 = bitstream_read_number(stream, 10);
		else if (message->value54 == 3)
			message->value6c = bitstream_read_number(stream, 10);
	}
	message->flag70 = bitstream_read_flag(stream);
	if (message->flag70)
		message->value74 = bitstream_read_number(stream, 5);
	message->flag88 = bitstream_read_flag(stream);
	if (message->flag88)
	{
		message->flag89 = bitstream_read_flag(stream);
		if (message->flag89)
			valid = session_summary_decode(stream, message->data8c);
	}
	message->flag78 = bitstream_read_flag(stream);
	if (message->flag78)
	{
		message->flag79 = bitstream_read_flag(stream);
		if (message->flag79)
			bitstream_read_buffer(stream, message->data80, 0x40);
	}
	message->flag394 = bitstream_read_flag(stream);
	if (message->flag394)
	{
		message->value398 = bitstream_read_number(stream, 0x20);
		message->value39c = bitstream_read_number(stream, 0x20);
		read_byte_string(stream, message->string, 0x80);
	}
	message->flag420 = bitstream_read_flag(stream);
	if (message->flag420)
		bitstream_read_buffer(stream, message->data428, 0x40);
	message->flag430 = bitstream_read_flag(stream);
	if (message->flag430)
		message->value434 = bitstream_read_number(stream, 0x20);
	message->flag438 = bitstream_read_flag(stream);
	if (message->flag438)
		message->value43c = bitstream_read_number(stream, 2);
	message->flag440 = bitstream_read_flag(stream);
	if (message->flag440)
		valid = valid && game_variant_decode(stream, message->data444);
	message->flag574 = bitstream_read_flag(stream);
	if (message->flag574)
		bitstream_read_wide_string(stream, message->words, 0x20);
	message->flag5b6 = bitstream_read_flag(stream);
	if (message->flag5b6)
	{
		message->flag5b7 = bitstream_read_flag(stream);
		if (message->flag5b7)
		{
			message->mask = bitstream_read_number(stream, 0x10);
			for (long address_index = 0; address_index < 16; address_index++)
			{
				if (message->mask & (1 << address_index))
				{
					long j;
					bitstream_read_buffer(stream, message->addresses[address_index], 0x30);
					for (j = 0; j < address_index; j++)
					{
						if ((message->mask & (1 << j)) && memcmp(message->addresses[address_index], message->addresses[j], 6) == 0)
							valid = false;
					}
				}
			}
			for (long entry_index = 0; entry_index < 16; entry_index++)
			{
				message->entries[entry_index].flag0 = stream_read_bit(stream);
				if (message->entries[entry_index].flag0)
				{
					message->entries[entry_index].flag1 = stream_read_bit(stream);
					if (message->entries[entry_index].flag1)
					{
						message->entries[entry_index].value1 = NONE;
						message->entries[entry_index].value2 = NONE;
					}
					else
					{
						bitstream_read_buffer(stream, message->entries[entry_index].address, 0x30);
						message->entries[entry_index].value1 = (word)bitstream_read_number(stream, 2);
						message->entries[entry_index].value2 = bitstream_read_number(stream, 2);
					}
					bitstream_read_buffer(stream, message->entries[entry_index].unknown0e, 0x60);
					byte entry_valid = player_properties_decode(stream, message->entries[entry_index].unknown1c);
					valid = valid && entry_valid;
					if (valid)
					{
						long j;
						if (!message->entries[entry_index].flag1)
						{
							long found = NONE;
							for (j = 0; j < 16; j++)
							{
								if ((message->mask & (1 << j)) && memcmp(message->addresses[j], message->entries[entry_index].address, 6) == 0)
									found = j;
							}
							valid = found != NONE;
						}
						for (j = 0; j < entry_index; j++)
						{
							if (message->entries[j].flag0)
							{
								valid = valid && memcmp(message->entries[entry_index].unknown0e, message->entries[j].unknown0e, 12) != 0;
								if (!message->entries[entry_index].flag1)
								{
									if (memcmp(message->entries[entry_index].address, message->entries[j].address, 6) == 0)
										valid = valid && message->entries[entry_index].value1 != message->entries[j].value1 && message->entries[entry_index].value2 != message->entries[j].value2;
								}
							}
						}
					}
				}
			}
		}
	}
	message->flag1464 = stream_read_bit(stream);
	if (message->flag1464)
		message->flag1465 = stream_read_bit(stream);
	message->flag1466 = stream_read_bit(stream);
	if (message->flag1466)
	{
		message->value1468 = (short)(bitstream_read_number(stream, 3) - 1);
		if (valid && (message->value1468 == NONE || (message->value1468 >= 0 && message->value1468 < 4)))
			valid = true;
		else
			valid = false;
	}
	message->flag146a = stream_read_bit(stream);
	if (message->flag146a)
	{
		message->flag146b = stream_read_bit(stream);
		message->value146c = bitstream_read_number(stream, 12);
		message->value1470 = bitstream_read_number(stream, 2);
		if (message->value1470 == 1 || message->value1470 == 2)
			message->value1474 = bitstream_read_number(stream, 12);
		else
			message->value1474 = NONE;
		if (message->value1470 == 1)
			bitstream_read_buffer(stream, message->data1478, 0x60);
	}
	message->flag1484 = stream_read_bit(stream);
	if (message->flag1484)
	{
		message->flag1485 = stream_read_bit(stream);
		if (message->flag1485)
        {
            bool decoded = session_destination_decode(stream, &message->data1488);
            valid = valid && decoded;
        }
	}
	message->flag14cc = stream_read_bit(stream);
	if (message->flag14cc)
		message->value14d0 = bitstream_read_number(stream, 5) - 1;
	valid = valid && !stream_overflowed(stream) && (message->value2 == NONE || message->value2 < message->value1);
	if (message->flag10)
		valid = valid && message->value14 > 0 && message->value14 < 19 && message->value18 >= 0;
	if (message->flag1c)
		valid = valid && message->value20 >= 0 && message->value20 < 9;
	if (message->flag24)
		valid = valid && message->value28 >= 0 && message->value28 < 3;
	if (message->flag2c)
		valid = valid && message->value30 > 0 && message->value30 <= 16 && message->value34 > 0 && message->value34 <= 16;
	if (message->flag42)
		valid = valid && message->value44 >= 0 && message->value44 < 3;
	if (message->flag4a)
		valid = valid && (message->value4c == NONE || (message->value4c >= 0 && message->value4c < 16));
	if (message->flag52)
	{
		valid = valid && message->value54 >= 0 && message->value54 < 5;
		if (message->value54 == 1)
			valid = valid && message->value58 >= 0 && message->value58 <= 15 && message->value5c >= 0 && message->value5c <= 15 && message->value60 >= 0 && message->value60 <= 63 && message->value64 >= 0 && message->value64 <= 1023;
	}
	if (message->flag70)
		valid = valid && message->value74 >= 0 && message->value74 < 20;
	if (message->flag438)
		valid = valid && message->value43c >= 0 && message->value43c < 3;
	if (message->flag146a)
	{
		valid = valid && message->value146c >= 0 && message->value1470 >= 0 && message->value1470 < 3;
		if (message->value1470 == 1 || message->value1470 == 2)
			valid = valid && message->value1474 >= 0;
		else
			valid = valid && message->value1474 == NONE;
	}
	if (message->flag14cc)
		valid = valid && (PIN(message->value14d0, 0, 15) == message->value14d0 || message->value14d0 == NONE);
	return valid;
}

/* the parameters-request message, 0x59c bytes: a run of optional fields,
   each preceded by a flag */
struct s_message_parameters_request
{
	s_message_header header;
	bool has_value0;
	long value0;
	bool has_value1;
	long value1;
	bool has_value2;
	long value2;
	bool has_value3;
	long value3;
	bool has_flag4;
	bool flag4;
	bool has_value5;
	long value5;
	bool has_flag6;
	bool flag6;
	bool has_value7;
	long value7;
	bool has_part8;
	bool part8_valid;
	dword part8[0xc2];
	bool has_name;
	dword name_value0;
	dword name_value1;
	byte name[0x80];
	bool has_value10;
	long value10;
	bool has_part11;
	dword part11[0x4c];
	bool has_words;
	word words[0x20];
	bool has_flag13;
	bool flag13;
	bool has_value14;
	short value14;
	bool has_part15;
	bool part15_valid;
	s_parameters_part part15;
};

// Writes a parameters request message to a bit stream, each field only when its flag is set.
// @retail 0xb14a0
void __stdcall message_parameters_request_encode(s_bitstream *stream, long size, void *message_)
{
	s_message_parameters_request *message = (s_message_parameters_request *)message_;

	bitstream_write_buffer(stream, message, 0x40);
	stream_write_bit(stream, message->has_value0);
	if (message->has_value0)
		stream_write_checked(stream, message->value0, 5);
	stream_write_bit(stream, message->has_value1);
	if (message->has_value1)
		stream_write_checked(stream, message->value1, 4);
	stream_write_bit(stream, message->has_value2);
	if (message->has_value2)
		stream_write_checked(stream, message->value2, 2);
	stream_write_bit(stream, message->has_value3);
	if (message->has_value3)
		stream_write_checked(stream, message->value3, 2);
	stream_write_bit(stream, message->has_flag4);
	if (message->has_flag4)
		stream_write_bit(stream, message->flag4);
	stream_write_bit(stream, message->has_value5);
	if (message->has_value5)
		stream_write_checked(stream, message->value5 + 1, 5);
	stream_write_bit(stream, message->has_flag6);
	if (message->has_flag6)
		stream_write_bit(stream, message->flag6);
	stream_write_bit(stream, message->has_value7);
	if (message->has_value7)
		stream_write_checked(stream, message->value7, 5);
	stream_write_bit(stream, message->has_part8);
	if (message->has_part8)
	{
		stream_write_bit(stream, message->part8_valid);
		if (message->part8_valid)
			session_summary_encode(message->part8, stream);
	}
	stream_write_bit(stream, message->has_name);
	if (message->has_name)
	{
		bitstream_write_number(stream, message->name_value0, 32);
		bitstream_write_number(stream, message->name_value1, 32);
		for (long i = 0; i < 0x80; i++)
		{
			byte c = message->name[i];
			bitstream_write_number(stream, c, 8);
			if (c == 0)
				break;
		}
	}
	stream_write_bit(stream, message->has_value10);
	if (message->has_value10)
		stream_write_checked(stream, message->value10, 2);
	stream_write_bit(stream, message->has_part11);
	if (message->has_part11)
		game_variant_encode(stream, message->part11);
	stream_write_bit(stream, message->has_words);
	if (message->has_words)
	{
		for (long i = 0; i < 0x20; i++)
		{
			word w = message->words[i];
			bitstream_write_number(stream, w, 16);
			if (w == 0)
				break;
		}
	}
	stream_write_bit(stream, message->has_flag13);
	if (message->has_flag13)
		stream_write_bit(stream, message->flag13);
	stream_write_bit(stream, message->has_value14);
	if (message->has_value14)
		stream_write_checked(stream, message->value14 + 1, 3);
	stream_write_bit(stream, message->has_part15);
	if (message->has_part15)
	{
		stream_write_bit(stream, message->part15_valid);
		if (message->part15_valid)
			session_destination_encode(&message->part15, stream);
	}
}

// Reads a parameters request message and tells whether all its fields are in range.
// @retail 0xb1c80
bool __stdcall message_parameters_request_decode(s_bitstream *stream, long size, void *message_)
{
	s_message_parameters_request *message = (s_message_parameters_request *)message_;
	bool valid = true;

	bitstream_read_buffer(stream, message, 0x40);
	message->has_value0 = bitstream_read_flag(stream);
	if (message->has_value0)
		message->value0 = bitstream_read_number(stream, 5);
	message->has_value1 = bitstream_read_flag(stream);
	if (message->has_value1)
		message->value1 = bitstream_read_number(stream, 4);
	message->has_value2 = bitstream_read_flag(stream);
	if (message->has_value2)
		message->value2 = bitstream_read_number(stream, 2);
	message->has_value3 = bitstream_read_flag(stream);
	if (message->has_value3)
		message->value3 = bitstream_read_number(stream, 2);
	message->has_flag4 = bitstream_read_flag(stream);
	if (message->has_flag4)
		message->flag4 = bitstream_read_flag(stream);
	message->has_value5 = bitstream_read_flag(stream);
	if (message->has_value5)
		message->value5 = bitstream_read_number(stream, 5) - 1;
	message->has_flag6 = bitstream_read_flag(stream);
	if (message->has_flag6)
		message->flag6 = bitstream_read_flag(stream);
	message->has_value7 = bitstream_read_flag(stream);
	if (message->has_value7)
		message->value7 = bitstream_read_number(stream, 5);
	message->has_part8 = bitstream_read_flag(stream);
	if (message->has_part8)
	{
		message->part8_valid = bitstream_read_flag(stream);
		if (message->part8_valid)
		{
			byte const &decoded = session_summary_decode(stream, message->part8);
			valid = decoded != 0;
		}
	}
	message->has_name = bitstream_read_flag(stream);
	if (message->has_name)
	{
		message->name_value0 = bitstream_read_number(stream, 32);
		message->name_value1 = bitstream_read_number(stream, 32);
		read_byte_string(stream, message->name, 0x80);
	}
	message->has_value10 = bitstream_read_flag(stream);
	if (message->has_value10)
		message->value10 = bitstream_read_number(stream, 2);
	message->has_part11 = bitstream_read_flag(stream);
	if (message->has_part11)
		valid = valid && game_variant_decode(stream, message->part11);
	message->has_words = bitstream_read_flag(stream);
	if (message->has_words)
		bitstream_read_wide_string(stream, message->words, 0x20);
	message->has_flag13 = bitstream_read_flag(stream);
	if (message->has_flag13)
		message->flag13 = bitstream_read_flag(stream);
	message->has_value14 = bitstream_read_flag(stream);
	if (message->has_value14)
	{
		message->value14 = (short)(bitstream_read_number(stream, 3) - 1);
		valid = valid && (message->value14 == -1 || (message->value14 >= 0 && message->value14 < 4));
	}
	message->has_part15 = bitstream_read_flag(stream);
	if (message->has_part15)
	{
		message->part15_valid = bitstream_read_flag(stream);
		if (message->part15_valid)
		{
			bool decoded = session_destination_decode(stream, &message->part15);
			valid = valid && decoded;
		}
	}
	bool result = valid && !stream_overflowed(stream);
	if (message->has_value0)
		result = result && message->value0 > 0 && message->value0 < 0x13;
	if (message->has_value1)
		result = result && message->value1 >= 0 && message->value1 < 9;
	if (message->has_value2)
		result = result && message->value2 >= 0 && message->value2 < 3;
	if (message->has_value3)
		result = result && message->value3 >= 0 && message->value3 < 3;
	if (message->has_value5)
		result = result && (message->value5 == NONE || (message->value5 >= 0 && message->value5 < 0x10));
	if (message->has_value7)
		result = result && message->value7 >= 0 && message->value7 < 0x14;
	if (message->has_value10)
		result = result && message->value10 >= 0 && message->value10 < 3;
	return result;
}

/* the countdown-timer message, 0x20 bytes */
struct s_message_countdown_timer
{
	s_message_header header;
	bool flag;
	long value;
	long kind;
	byte data[0xc];
};

// Writes a countdown timer message to a bit stream.
// @retail 0xb1fd0
void __stdcall message_countdown_timer_encode(s_bitstream *stream, long size, void *message_)
{
	s_message_countdown_timer *message = (s_message_countdown_timer *)message_;

	bitstream_write_buffer(stream, message, 0x40);
	stream_write_bit(stream, message->flag);
	stream_write_checked(stream, message->value, 12);
	stream_write_checked(stream, message->kind, 2);
	if (message->kind == 1)
		bitstream_write_buffer(stream, message->data, 0x60);
}

// Reads a countdown timer message and tells whether it is valid.
// @retail 0xb20c0
bool __stdcall message_countdown_timer_decode(s_bitstream *stream, long size, void *message_)
{
	s_message_countdown_timer *message = (s_message_countdown_timer *)message_;

	bitstream_read_buffer(stream, message, 0x40);
	message->flag = bitstream_read_flag(stream);
	message->value = bitstream_read_number(stream, 12);
	message->kind = bitstream_read_number(stream, 2);
	if (message->kind == 1)
		bitstream_read_buffer(stream, message->data, 0x60);
	if (!stream_overflowed(stream) && message->value >= 0 && message->kind >= 0 && message->kind < 3)
		return true;
	return false;
}

/* the mode-acknowledge message, 0x10 bytes */
struct s_message_mode_acknowledge
{
	s_message_header header;
	long mode;
	long value;
};

// Writes a mode acknowledge message to a bit stream.
// @retail 0xb2140
void __stdcall message_mode_acknowledge_encode(s_bitstream *stream, long size, void *message_)
{
	s_message_mode_acknowledge *message = (s_message_mode_acknowledge *)message_;

	bitstream_write_buffer(stream, message, 0x40);
	stream_write_checked(stream, message->mode, 5);
	bitstream_write_number(stream, message->value, 32);
}

// Reads a mode acknowledge message and tells whether it is valid.
// @retail 0xb21b0
bool __stdcall message_mode_acknowledge_decode(s_bitstream *stream, long size, void *message_)
{
	s_message_mode_acknowledge *message = (s_message_mode_acknowledge *)message_;

	bitstream_read_buffer(stream, message, 0x40);
	message->mode = bitstream_read_number(stream, 5);
	message->value = bitstream_read_number(stream, 32);
	if (!stream_overflowed(stream) && message->mode > 0 && message->mode < 0x13 && message->value >= 0)
		return true;
	return false;
}

// @retail 0xb2220
void network_message_types_register_session_parameters(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_parameters_update, "parameters-update", 0x14d8, message_parameters_update_encode, message_parameters_update_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_parameters_request, "parameters-request", 0x59c, message_parameters_request_encode, message_parameters_request_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_countdown_timer, "countdown-timer", 0x20, message_countdown_timer_encode, message_countdown_timer_decode);
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_mode_acknowledge, "mode-acknowledge", 0x10, message_mode_acknowledge_encode, message_mode_acknowledge_decode);
}

// Writes the kind, id, key and address of the session that this one is to move to.
// @retail 0xb2330
void session_destination_encode(s_parameters_part *part, s_bitstream *stream)
{
	stream_write_checked(stream, part->unknown00, 1);
	bitstream_write_buffer(stream, part->unknown04, 0x40);
	bitstream_write_buffer(stream, part->unknown0c, 0x80);
	bitstream_write_buffer(stream, part->unknown1c, 0x120);
	stream_write_checked(stream, part->unknown40, 2);
}

// Reads the kind, id, key and address of the session to move to, and tells whether they are in range.
// @retail 0xb23d0
bool session_destination_decode(s_bitstream *stream, s_parameters_part *part)
{
	part->unknown00 = bitstream_read_number(stream, 1);
	bitstream_read_buffer(stream, part->unknown04, 0x40);
	bitstream_read_buffer(stream, part->unknown0c, 0x80);
	bitstream_read_buffer(stream, part->unknown1c, 0x120);
	part->unknown40 = bitstream_read_number(stream, 2);
	if (part->unknown00 >= 0 && part->unknown00 < 2 && part->unknown40 >= 0 && part->unknown40 < 3)
		return true;
	return false;
}
