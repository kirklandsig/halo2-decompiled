// @flags /O2 /Gr
/* Peers request changes to session settings, and the host sends the resulting settings back.
   These message formats also carry the start countdown and acknowledgements of mode changes.
   Each decoder returns whether the message passes its checks. */

#include "base_definitions.h"
#include "bitstream.h"
#include "bitstream_vectors.h"
#include "network_message_types.h"
#include <string.h>

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* The first 64 bits of each message identify the session. */
struct s_message_header
{
	byte data[8];
};

/* The game roster has 16 entries of 0xe4 bytes each, starting at offset 0x624 in the update.
   Entries for departed players retain their identity and properties but omit the address and controls. */
struct s_message_parameters_update_player
{
	bool present;
	bool flag;  /* The decoder calls this has_left. */
	short local_user_index;
	long controller_index;
	byte address[6];
	byte key[12];
	byte unknown1a[2];
	byte data[0xc8];
};

/* This is the encoder's view of s_message_parameters_update_received. The fields correspond
   in memory, even where the bit stream sends them in a different order. */
struct s_message_parameters_update
{
	byte nonce[8];
	dword update_count;
	long baseline_update_count;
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

// A full update uses NONE for the baseline. For a change, the host sets a bit for each group
// that differs from the baseline. A second bit lets the host clear a summary, roster or destination.
// @retail 0x000af890
void __stdcall message_parameters_update_encode(s_bitstream *stream, long size, s_message_parameters_update *message)
{
	long i;

	bitstream_write_buffer(stream, message->nonce, 64);
	bitstream_write_number(stream, message->update_count, 32);
	if (message->baseline_update_count == NONE)
	{
		stream_write_bit(stream, true);
	}
	else
	{
		stream_write_bit(stream, false);
		bitstream_write_number(stream, message->baseline_update_count, 32);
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

	// Four bits cover machine and player limits of 1 through 16 by storing each limit minus one.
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

	// The summary precedes the round identifier in the stream.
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
			// The mask selects machine addresses. Each player slot has its own presence bit.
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
						stream_write_checked(stream, entry->local_user_index, 2);
						stream_write_checked(stream, entry->controller_index, 2);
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

struct s_message_parameters_received_player
{
	bool is_present;
	bool has_left;
	short local_user_index;
	dword controller_index;
	byte address[6];
	byte user_identity[12];
	byte unknown1a[2];
	byte player_properties[0xc8];
};

struct s_message_parameters_update_received
{
	s_message_header header;
	long update_count;
	long baseline_update_count;
	bool has_mode_update;
	bool requires_mode_acknowledgement;
	byte unknown12[2];
	long lifecycle_state;
	long mode_change_count;
	bool has_language;
	byte unknown1d[3];
	long language;
	bool has_privacy;
	byte unknown25[3];
	long privacy;
	bool has_capacity_limits;
	byte unknown2d[3];
	long maximum_member_count;
	long player_capacity;
	bool has_listing_update;
	bool has_listing_id;
	byte listing_id[8];
	bool has_lobby_type;
	byte unknown43;
	long lobby_type;
	bool has_end_request_update;
	bool game_end_requested;
	bool has_hopper_update;
	byte unknown4b;
	long playlist_selection;
	bool has_stop_request_update;
	bool matchmaking_stop_requested;
	bool has_matchmaking_progress;
	byte unknown53;
	long progress_kind;
	long search_step;
	long search_step_limit;
	long search_result_count;
	long filled_public_slot_count;
	long gathering_time;
	long start_delay_time;
	bool has_matchmaking_result;
	byte unknown71[3];
	long lobby_status;
	bool has_round_update;
	bool has_round_id;
	byte unknown7a[6];
	byte arbitration_key[8];
	bool has_summary_update;
	bool has_summary;
	byte unknown8a[2];
	byte session_summary[0x308];
	bool has_map_update;
	byte unknown395[3];
	long campaign_id;
	long map_id;
	byte string[0x80];
	bool has_game_id;
	byte unknown421[7];
	byte match_identifier[8];
	bool has_random_seed;
	byte unknown431[3];
	long initial_random_state;
	bool has_session_kind;
	byte unknown439[3];
	long session_kind;
	bool has_game_variant;
	byte unknown441[3];
	byte multiplayer_rules[0x130];
	bool has_name;
	byte unknown575;
	word words[32];
	bool has_roster_update;
	bool has_game_roster;
	dword mask;
	byte addresses[16][6];
	byte unknown61c[8];
	s_message_parameters_received_player entries[16];
	bool has_editing_status;
	bool leader_is_editing;
	bool has_difficulty_update;
	byte unknown1467;
	short difficulty_index;
	bool has_countdown_update;
	bool countdown_active;
	long countdown_time;
	long countdown_mode;
	long countdown_delay_time;
	byte delaying_player_id[12];
	bool has_destination_update;
	bool has_destination;
	byte unknown1486[2];
	s_parameters_part destination;
	bool has_voice_relay_update;
	byte unknown14cd[3];
	long voice_relay_member_index;
};

// The decoder checks the settings and roster and requires the update to follow its baseline.
// network_session_merge_parameters_update checks the baseline against the receiver's current version.
// @retail 0xb0900
bool __stdcall message_parameters_update_decode(s_bitstream *stream, long unused, s_message_parameters_update_received *message)
{
	bool valid = true;
	bitstream_read_buffer(stream, message, 0x40);
	message->update_count = bitstream_read_number(stream, 0x20);
	if (bitstream_read_flag(stream))
		message->baseline_update_count = NONE;
	else
		message->baseline_update_count = bitstream_read_number(stream, 0x20);
	message->has_mode_update = bitstream_read_flag(stream);
	if (message->has_mode_update)
	{
		message->requires_mode_acknowledgement = bitstream_read_flag(stream);
		message->mode_change_count = bitstream_read_number(stream, 0x20);
		message->lifecycle_state = bitstream_read_number(stream, 5);
	}
	message->has_language = bitstream_read_flag(stream);
	if (message->has_language)
		message->language = bitstream_read_number(stream, 4);
	message->has_privacy = bitstream_read_flag(stream);
	if (message->has_privacy)
		message->privacy = bitstream_read_number(stream, 2);
	message->has_listing_update = bitstream_read_flag(stream);
	if (message->has_listing_update)
	{
		message->has_listing_id = bitstream_read_flag(stream);
		if (message->has_listing_id)
			bitstream_read_buffer(stream, message->listing_id, 0x40);
	}
	message->has_capacity_limits = bitstream_read_flag(stream);
	if (message->has_capacity_limits)
	{
		message->maximum_member_count = bitstream_read_number(stream, 4) + 1;
		message->player_capacity = bitstream_read_number(stream, 4) + 1;
	}
	message->has_lobby_type = bitstream_read_flag(stream);
	if (message->has_lobby_type)
		message->lobby_type = bitstream_read_number(stream, 2);
	message->has_end_request_update = bitstream_read_flag(stream);
	if (message->has_end_request_update)
		message->game_end_requested = bitstream_read_flag(stream);
	message->has_hopper_update = bitstream_read_flag(stream);
	if (message->has_hopper_update)
		message->playlist_selection = bitstream_read_number(stream, 5) - 1;
	message->has_stop_request_update = bitstream_read_flag(stream);
	if (message->has_stop_request_update)
		message->matchmaking_stop_requested = bitstream_read_flag(stream);
	message->has_matchmaking_progress = bitstream_read_flag(stream);
	if (message->has_matchmaking_progress)
	{
		message->progress_kind = bitstream_read_number(stream, 3);
		if (message->progress_kind == 1)
		{
			message->search_step = bitstream_read_number(stream, 4);
			message->search_step_limit = bitstream_read_number(stream, 4);
			message->search_result_count = bitstream_read_number(stream, 6);
			message->filled_public_slot_count = bitstream_read_number(stream, 10);
		}
		else if (message->progress_kind == 2)
			message->gathering_time = bitstream_read_number(stream, 10);
		else if (message->progress_kind == 3)
			message->start_delay_time = bitstream_read_number(stream, 10);
	}
	message->has_matchmaking_result = bitstream_read_flag(stream);
	if (message->has_matchmaking_result)
		message->lobby_status = bitstream_read_number(stream, 5);
	message->has_summary_update = bitstream_read_flag(stream);
	if (message->has_summary_update)
	{
		message->has_summary = bitstream_read_flag(stream);
		if (message->has_summary)
			valid = session_summary_decode(stream, message->session_summary);
	}
	message->has_round_update = bitstream_read_flag(stream);
	if (message->has_round_update)
	{
		message->has_round_id = bitstream_read_flag(stream);
		if (message->has_round_id)
			bitstream_read_buffer(stream, message->arbitration_key, 0x40);
	}
	message->has_map_update = bitstream_read_flag(stream);
	if (message->has_map_update)
	{
		message->campaign_id = bitstream_read_number(stream, 0x20);
		message->map_id = bitstream_read_number(stream, 0x20);
		read_byte_string(stream, message->string, 0x80);
	}
	message->has_game_id = bitstream_read_flag(stream);
	if (message->has_game_id)
		bitstream_read_buffer(stream, message->match_identifier, 0x40);
	message->has_random_seed = bitstream_read_flag(stream);
	if (message->has_random_seed)
		message->initial_random_state = bitstream_read_number(stream, 0x20);
	message->has_session_kind = bitstream_read_flag(stream);
	if (message->has_session_kind)
		message->session_kind = bitstream_read_number(stream, 2);
	message->has_game_variant = bitstream_read_flag(stream);
	if (message->has_game_variant)
		valid = valid && game_variant_decode(stream, message->multiplayer_rules);
	message->has_name = bitstream_read_flag(stream);
	if (message->has_name)
		bitstream_read_wide_string(stream, message->words, 0x20);
	message->has_roster_update = bitstream_read_flag(stream);
	if (message->has_roster_update)
	{
		message->has_game_roster = bitstream_read_flag(stream);
		if (message->has_game_roster)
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
			// Player IDs stay unique even after departure. Active players need a listed
			// machine and distinct local slots and controllers on that machine.
			for (long entry_index = 0; entry_index < 16; entry_index++)
			{
				message->entries[entry_index].is_present = stream_read_bit(stream);
				if (message->entries[entry_index].is_present)
				{
					message->entries[entry_index].has_left = stream_read_bit(stream);
					if (message->entries[entry_index].has_left)
					{
						message->entries[entry_index].local_user_index = NONE;
						message->entries[entry_index].controller_index = NONE;
					}
					else
					{
						bitstream_read_buffer(stream, message->entries[entry_index].address, 0x30);
						message->entries[entry_index].local_user_index = (word)bitstream_read_number(stream, 2);
						message->entries[entry_index].controller_index = bitstream_read_number(stream, 2);
					}
					bitstream_read_buffer(stream, message->entries[entry_index].user_identity, 0x60);
					byte entry_valid = player_properties_decode(stream, message->entries[entry_index].player_properties);
					valid = valid && entry_valid;
					if (valid)
					{
						long j;
						if (!message->entries[entry_index].has_left)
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
							if (message->entries[j].is_present)
							{
								valid = valid && memcmp(message->entries[entry_index].user_identity, message->entries[j].user_identity, 12) != 0;
								if (!message->entries[entry_index].has_left)
								{
									if (memcmp(message->entries[entry_index].address, message->entries[j].address, 6) == 0)
										valid = valid && message->entries[entry_index].local_user_index != message->entries[j].local_user_index && message->entries[entry_index].controller_index != message->entries[j].controller_index;
								}
							}
						}
					}
				}
			}
		}
	}
	message->has_editing_status = stream_read_bit(stream);
	if (message->has_editing_status)
		message->leader_is_editing = stream_read_bit(stream);
	message->has_difficulty_update = stream_read_bit(stream);
	if (message->has_difficulty_update)
	{
		message->difficulty_index = (short)(bitstream_read_number(stream, 3) - 1);
		if (valid && (message->difficulty_index == NONE || (message->difficulty_index >= 0 && message->difficulty_index < 4)))
			valid = true;
		else
			valid = false;
	}
	message->has_countdown_update = stream_read_bit(stream);
	if (message->has_countdown_update)
	{
		message->countdown_active = stream_read_bit(stream);
		message->countdown_time = bitstream_read_number(stream, 12);
		message->countdown_mode = bitstream_read_number(stream, 2);
		if (message->countdown_mode == 1 || message->countdown_mode == 2)
			message->countdown_delay_time = bitstream_read_number(stream, 12);
		else
			message->countdown_delay_time = NONE;
		if (message->countdown_mode == 1)
			bitstream_read_buffer(stream, message->delaying_player_id, 0x60);
	}
	message->has_destination_update = stream_read_bit(stream);
	if (message->has_destination_update)
	{
		message->has_destination = stream_read_bit(stream);
		if (message->has_destination)
        {
            bool decoded = session_destination_decode(stream, &message->destination);
            valid = valid && decoded;
        }
	}
	message->has_voice_relay_update = stream_read_bit(stream);
	if (message->has_voice_relay_update)
		message->voice_relay_member_index = bitstream_read_number(stream, 5) - 1;
	valid = valid && !stream_overflowed(stream) && (message->baseline_update_count == NONE || message->baseline_update_count < message->update_count);
	if (message->has_mode_update)
		valid = valid && message->lifecycle_state > 0 && message->lifecycle_state < 19 && message->mode_change_count >= 0;
	if (message->has_language)
		valid = valid && message->language >= 0 && message->language < 9;
	if (message->has_privacy)
		valid = valid && message->privacy >= 0 && message->privacy < 3;
	if (message->has_capacity_limits)
		valid = valid && message->maximum_member_count > 0 && message->maximum_member_count <= 16 && message->player_capacity > 0 && message->player_capacity <= 16;
	if (message->has_lobby_type)
		valid = valid && message->lobby_type >= 0 && message->lobby_type < 3;
	if (message->has_hopper_update)
		valid = valid && (message->playlist_selection == NONE || (message->playlist_selection >= 0 && message->playlist_selection < 16));
	if (message->has_matchmaking_progress)
	{
		valid = valid && message->progress_kind >= 0 && message->progress_kind < 5;
		if (message->progress_kind == 1)
			valid = valid && message->search_step >= 0 && message->search_step <= 15 && message->search_step_limit >= 0 && message->search_step_limit <= 15 && message->search_result_count >= 0 && message->search_result_count <= 63 && message->filled_public_slot_count >= 0 && message->filled_public_slot_count <= 1023;
	}
	if (message->has_matchmaking_result)
		valid = valid && message->lobby_status >= 0 && message->lobby_status < 20;
	if (message->has_session_kind)
		valid = valid && message->session_kind >= 0 && message->session_kind < 3;
	if (message->has_countdown_update)
	{
		valid = valid && message->countdown_time >= 0 && message->countdown_mode >= 0 && message->countdown_mode < 3;
		if (message->countdown_mode == 1 || message->countdown_mode == 2)
			valid = valid && message->countdown_delay_time >= 0;
		else
			valid = valid && message->countdown_delay_time == NONE;
	}
	if (message->has_voice_relay_update)
		valid = valid && (PIN(message->voice_relay_member_index, 0, 15) == message->voice_relay_member_index || message->voice_relay_member_index == NONE);
	return valid;
}

/* A peer marks each setting it wants to change in this 0x59c-byte request. The host accepts
   most changes only from the leader, but any member can ask to stop matchmaking. */
struct s_message_parameters_request
{
	s_message_header header;
	bool has_value0;
	long requested_state;
	bool has_value1;
	long language;
	bool has_value2;
	long privacy;
	bool has_value3;
	long lobby_type;
	bool has_flag4;
	bool game_end_requested;
	bool has_value5;
	long playlist_selection;
	bool has_flag6;
	bool matchmaking_stop_requested;
	bool has_value7;
	long lobby_notice;
	bool has_part8;
	bool part8_valid;
	dword part8[0xc2];
	bool has_name;
	dword name_value0;
	dword name_value1;
	byte name[0x80];
	bool has_value10;
	long session_kind;
	bool has_part11;
	dword part11[0x4c];
	bool has_words;
	word words[0x20];
	bool has_flag13;
	bool leader_is_editing;
	bool has_value14;
	short mission_challenge_level;
	bool has_part15;
	bool part15_valid;
	s_parameters_part part15;
};

// The summary and destination each have two flags. The first requests a change, and the second
// distinguishes a replacement from a request to clear the old value.
// @retail 0xb14a0
void __stdcall message_parameters_request_encode(s_bitstream *stream, long size, void *message_)
{
	s_message_parameters_request *message = (s_message_parameters_request *)message_;

	bitstream_write_buffer(stream, message, 0x40);
	stream_write_bit(stream, message->has_value0);
	if (message->has_value0)
		stream_write_checked(stream, message->requested_state, 5);
	stream_write_bit(stream, message->has_value1);
	if (message->has_value1)
		stream_write_checked(stream, message->language, 4);
	stream_write_bit(stream, message->has_value2);
	if (message->has_value2)
		stream_write_checked(stream, message->privacy, 2);
	stream_write_bit(stream, message->has_value3);
	if (message->has_value3)
		stream_write_checked(stream, message->lobby_type, 2);
	stream_write_bit(stream, message->has_flag4);
	if (message->has_flag4)
		stream_write_bit(stream, message->game_end_requested);
	stream_write_bit(stream, message->has_value5);
	if (message->has_value5)
		stream_write_checked(stream, message->playlist_selection + 1, 5);
	stream_write_bit(stream, message->has_flag6);
	if (message->has_flag6)
		stream_write_bit(stream, message->matchmaking_stop_requested);
	stream_write_bit(stream, message->has_value7);
	if (message->has_value7)
		stream_write_checked(stream, message->lobby_notice, 5);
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
		stream_write_checked(stream, message->session_kind, 2);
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
		stream_write_bit(stream, message->leader_is_editing);
	stream_write_bit(stream, message->has_value14);
	if (message->has_value14)
		stream_write_checked(stream, message->mission_challenge_level + 1, 3);
	stream_write_bit(stream, message->has_part15);
	if (message->has_part15)
	{
		stream_write_bit(stream, message->part15_valid);
		if (message->part15_valid)
			session_destination_encode(&message->part15, stream);
	}
}

// The request uses zero on the wire for an unset playlist or difficulty. The decoder accepts
// playlist indices 0 through 15 and difficulty levels 0 through 3 in addition to NONE.
// @retail 0xb1c80
bool __stdcall message_parameters_request_decode(s_bitstream *stream, long size, void *message_)
{
	s_message_parameters_request *message = (s_message_parameters_request *)message_;
	bool valid = true;

	bitstream_read_buffer(stream, message, 0x40);
	message->has_value0 = bitstream_read_flag(stream);
	if (message->has_value0)
		message->requested_state = bitstream_read_number(stream, 5);
	message->has_value1 = bitstream_read_flag(stream);
	if (message->has_value1)
		message->language = bitstream_read_number(stream, 4);
	message->has_value2 = bitstream_read_flag(stream);
	if (message->has_value2)
		message->privacy = bitstream_read_number(stream, 2);
	message->has_value3 = bitstream_read_flag(stream);
	if (message->has_value3)
		message->lobby_type = bitstream_read_number(stream, 2);
	message->has_flag4 = bitstream_read_flag(stream);
	if (message->has_flag4)
		message->game_end_requested = bitstream_read_flag(stream);
	message->has_value5 = bitstream_read_flag(stream);
	if (message->has_value5)
		message->playlist_selection = bitstream_read_number(stream, 5) - 1;
	message->has_flag6 = bitstream_read_flag(stream);
	if (message->has_flag6)
		message->matchmaking_stop_requested = bitstream_read_flag(stream);
	message->has_value7 = bitstream_read_flag(stream);
	if (message->has_value7)
		message->lobby_notice = bitstream_read_number(stream, 5);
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
		message->session_kind = bitstream_read_number(stream, 2);
	message->has_part11 = bitstream_read_flag(stream);
	if (message->has_part11)
		valid = valid && game_variant_decode(stream, message->part11);
	message->has_words = bitstream_read_flag(stream);
	if (message->has_words)
		bitstream_read_wide_string(stream, message->words, 0x20);
	message->has_flag13 = bitstream_read_flag(stream);
	if (message->has_flag13)
		message->leader_is_editing = bitstream_read_flag(stream);
	message->has_value14 = bitstream_read_flag(stream);
	if (message->has_value14)
	{
		message->mission_challenge_level = (short)(bitstream_read_number(stream, 3) - 1);
		valid = valid && (message->mission_challenge_level == -1 || (message->mission_challenge_level >= 0 && message->mission_challenge_level < 4));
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
		result = result && message->requested_state > 0 && message->requested_state < 0x13;
	if (message->has_value1)
		result = result && message->language >= 0 && message->language < 9;
	if (message->has_value2)
		result = result && message->privacy >= 0 && message->privacy < 3;
	if (message->has_value3)
		result = result && message->lobby_type >= 0 && message->lobby_type < 3;
	if (message->has_value5)
		result = result && (message->playlist_selection == NONE || (message->playlist_selection >= 0 && message->playlist_selection < 0x10));
	if (message->has_value7)
		result = result && message->lobby_notice >= 0 && message->lobby_notice < 0x14;
	if (message->has_value10)
		result = result && message->session_kind >= 0 && message->session_kind < 3;
	return result;
}

/* A peer sends the host this 0x20-byte countdown request. Only the leader can start or stop
   the countdown. Mode 1 identifies the player delaying the start. */
struct s_message_countdown_timer
{
	s_message_header header;
	bool flag;
	long value;
	long kind;
	byte data[0xc];
};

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

/* The host matches both the mode and the change count in this 0x10-byte reply.
   A late reply for an earlier change to the same mode cannot satisfy the current request. */
struct s_message_mode_acknowledge
{
	s_message_header header;
	long mode;
	long value;
};

// @retail 0xb2140
void __stdcall message_mode_acknowledge_encode(s_bitstream *stream, long size, void *message_)
{
	s_message_mode_acknowledge *message = (s_message_mode_acknowledge *)message_;

	bitstream_write_buffer(stream, message, 0x40);
	stream_write_checked(stream, message->mode, 5);
	bitstream_write_number(stream, message->value, 32);
}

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

// Requests and updates share the target session's connection details so the whole party can join it.
// @retail 0xb2330
void session_destination_encode(s_parameters_part *part, s_bitstream *stream)
{
	stream_write_checked(stream, part->uses_local_key, 1);
	bitstream_write_buffer(stream, part->session_id, 0x40);
	bitstream_write_buffer(stream, part->session_key, 0x80);
	bitstream_write_buffer(stream, part->host_address, 0x120);
	stream_write_checked(stream, part->network_mode, 2);
}

// Only network modes 0 through 2 are valid. The enclosing message checks for stream overflow.
// @retail 0xb23d0
bool session_destination_decode(s_bitstream *stream, s_parameters_part *part)
{
	part->uses_local_key = bitstream_read_number(stream, 1);
	bitstream_read_buffer(stream, part->session_id, 0x40);
	bitstream_read_buffer(stream, part->session_key, 0x80);
	bitstream_read_buffer(stream, part->host_address, 0x120);
	part->network_mode = bitstream_read_number(stream, 2);
	if (part->uses_local_key >= 0 && part->uses_local_key < 2 && part->network_mode >= 0 && part->network_mode < 3)
		return true;
	return false;
}
