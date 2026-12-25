// @flags /O2 /Ob1 /Gr
/* The host packs the session description into a bit stream for the browser.
   A search unpacks the reply and checks the session settings, slot counts and roster size. */

#include "base_definitions.h"
#include "globals.h"
#include "bitstream.h"
#include "network_session_description.h"
#include <xtl.h>
#include <string.h>
#include "unicode_strings.h"
#include "utf8_string.h"
#include "network_session_codecs.h"
#include "bitstream_reading_and_writing.h"

/* Each public or private slot count has its own limit of 16. The check does not add them together. */
// @retail 0x7b880
bool session_description_valid(const s_session_description *description)
{
	if (!description)
	{
		return false;
	}
	if (description->unlisted < 0 || description->unlisted >= 2)
	{
		return false;
	}
	if (description->protocol < 0 || description->protocol >= 5)
	{
		return false;
	}
	if (description->build != -1 && (description->build <= 0 || description->build > 0xfffe))
	{
		return false;
	}
	/* The original repeats the upper bound check on build, leaving compatible_build without one. */
	if (description->compatible_build != -1 && (description->compatible_build <= 0 || description->build > 0xfffe))
	{
		return false;
	}
	if (description->type < 0 || description->type >= 3)
	{
		return false;
	}
	if (description->local < 0 || description->local >= 3)
	{
		return false;
	}
	if (description->mode < 0 || description->mode >= 3)
	{
		return false;
	}
	if (description->public_open < 0 || description->public_open > k_session_description_maximum_players)
	{
		return false;
	}
	if (description->private_open < 0 || description->private_open > k_session_description_maximum_players)
	{
		return false;
	}
	if (description->public_used < 0 || description->public_used > k_session_description_maximum_players)
	{
		return false;
	}
	if (description->private_used < 0 || description->private_used > k_session_description_maximum_players)
	{
		return false;
	}
	if (description->variant < 0 || description->variant >= 5)
	{
		return false;
	}
	if (description->state < 0 || description->state >= 10)
	{
		return false;
	}
	if (description->scoring_kind < 0 || description->scoring_kind >= 3)
	{
		return false;
	}
	if (description->score_limit < 0)
	{
		return false;
	}
	if (description->player_count < 0 || description->player_count > k_session_description_maximum_players)
	{
		return false;
	}
	if (description->team_mask & 0xffffff00)
	{
		return false;
	}
	if (description->option != -1 && (description->option < 0 || description->option >= 4))
	{
		return false;
	}

	return true;
}

/* The second player count and team mask say what to read. The first pair says what to keep.
   The second count must cover the first, but the masks can differ. The decoder ignores
   the appearance check and rejects stream overflow or a failed session_description_valid check. */
// @retail 0x7c110
bool __stdcall session_description_decode(s_bitstream *stream, void *session)
{
	s_session_description *description = (s_session_description *)session;
	description->version = (word)bitstream_read_number(stream, 8);
	description->unlisted = (short)bitstream_read_number(stream, 2);
	description->protocol = bitstream_read_number(stream, 3);
	description->build = bitstream_read_number(stream, 16) - 1;
	description->compatible_build = bitstream_read_number(stream, 16) - 1;
	description->type = (short)bitstream_read_number(stream, 2);
	description->local = (short)bitstream_read_number(stream, 2);
	description->mode = (short)bitstream_read_number(stream, 2);
	char name[32];
	bitstream_read_buffer(stream, name, 256);
	utf8_string_to_utf16_string(name, (word *)description->name, 32);
	bitstream_read_buffer(stream, &description->session_id, 64);
	bitstream_read_buffer(stream, &description->key, 128);
	bitstream_read_buffer(stream, &description->host_address, 288);
	description->public_open = (short)bitstream_read_number(stream, 5);
	description->private_open = (short)bitstream_read_number(stream, 5);
	description->public_used = (short)bitstream_read_number(stream, 5);
	description->private_used = (short)bitstream_read_number(stream, 5);
	description->variant = (short)bitstream_read_number(stream, 3);
	description->state = (short)bitstream_read_number(stream, 4);
	description->game_type = bitstream_read_number(stream, 4);
	description->map = bitstream_read_number(stream, 32);
	description->option = bitstream_read_number(stream, 3) - 1;
	description->map_variant = bitstream_read_number(stream, 32);
	description->teams = bitstream_read_flag(stream);
	description->scoring_kind = bitstream_read_number(stream, 2);
	description->score_limit = bitstream_read_number(stream, 32);
	description->player_count = (short)bitstream_read_number(stream, 5);
	bool valid = description->player_count >= 0 && description->player_count <= k_session_description_maximum_players;
	long count = bitstream_read_number(stream, 5);
	valid = valid && count >= description->player_count && count <= k_session_description_maximum_players;
	if (count < description->player_count) count = description->player_count;
	else if (count > k_session_description_maximum_players) count = k_session_description_maximum_players;
	for (long i = 0; valid && i < count; i++)
	{
		s_session_player_identifier identifier;
		char name_buffer[32];
		s_player_appearance appearance;
		bitstream_read_buffer(stream, &identifier, 96);
		bitstream_read_buffer(stream, name_buffer, 256);
		long score = bitstream_read_number(stream, 32);
		long team = bitstream_read_number(stream, 5);
		player_appearance_decode(stream, &appearance);
		if (i < description->player_count)
		{
			description->player_id_list[i] = identifier;
			utf8_string_to_utf16_string(name_buffer, (word *)description->player_names[i], 32);
			description->player_scores[i] = score;
			description->player_teams[i] = (short)(team - 1);
			description->player_appearances[i] = appearance;
		}
	}
	description->team_mask = bitstream_read_number(stream, 8);
	dword sent_mask = bitstream_read_number(stream, 8);
	for (long team = 0; team < k_session_description_maximum_teams; team++)
	{
		if (sent_mask & (1 << team))
		{
			long score = bitstream_read_number(stream, 32);
			if (description->team_mask & (1 << team))
				description->team_scores[team] = score;
		}
	}
	description->optional_data_present = stream_read_bit(stream);
	if (description->optional_data_present)
		bitstream_read_buffer(stream, description->optional_data, 96);
	else
		memset(description->optional_data, 0, 12);
	if (valid && !stream_overflowed(stream) && session_description_valid(description))
		return true;
	return false;
}

/* The host sends matching counts and masks for the roster and scores. Names occupy 32 UTF-8
   bytes each. Adding one to the build numbers, difficulty and team indices encodes NONE as zero. */
// @retail 0x7ba10
void __stdcall session_description_encode(s_bitstream *stream, void *session)
{
	const s_session_description *description = (const s_session_description *)session;
	char name[32];
#if GAME_BUILD
	/* All 32 bytes are sent, to anybody on the network who looks for games. The original leaves behind the end of
	   the name what the stack held, on a PC now and then addresses of the program. */
	memset(name, 0, sizeof(name));
#endif
	utf16_string_to_utf8_string((const word *)description->name, name, 32);
	stream_write_checked(stream, description->version, 8);
	stream_write_checked(stream, description->unlisted, 2);
	stream_write_checked(stream, description->protocol, 3);
	stream_write_checked(stream, description->build + 1, 16);
	stream_write_checked(stream, description->compatible_build + 1, 16);
	stream_write_checked(stream, description->type, 2);
	stream_write_checked(stream, description->local, 2);
	stream_write_checked(stream, description->mode, 2);
	bitstream_write_buffer(stream, name, 256);
	bitstream_write_buffer(stream, &description->session_id, 64);
	bitstream_write_buffer(stream, &description->key, 128);
	bitstream_write_buffer(stream, &description->host_address, 288);
	stream_write_checked(stream, description->public_open, 5);
	stream_write_checked(stream, description->private_open, 5);
	stream_write_checked(stream, description->public_used, 5);
	stream_write_checked(stream, description->private_used, 5);
	stream_write_checked(stream, description->variant, 3);
	stream_write_checked(stream, description->state, 4);
	stream_write_checked(stream, description->game_type, 4);
	bitstream_write_number(stream, description->map, 32);
	stream_write_checked(stream, description->option + 1, 3);
	bitstream_write_number(stream, description->map_variant, 32);
	stream_write_bit(stream, description->teams);
	stream_write_checked(stream, description->scoring_kind, 2);
	bitstream_write_number(stream, description->score_limit, 32);
	stream_write_checked(stream, description->player_count, 5);
	long count = description->player_count;
	stream_write_checked(stream, count, 5);
	for (long i = 0; i < count; i++)
	{
		s_session_player_identifier identifier;
		s_player_appearance appearance;
		char name_buffer[32];
		long score = 0;
		short team = NONE;
		if (i < description->player_count)
		{
			identifier = description->player_id_list[i];
#if GAME_BUILD
			memset(name_buffer, 0, sizeof(name_buffer));
#else
			memcpy(name_buffer, description->player_names[i], sizeof(name_buffer));
#endif
			utf16_string_to_utf8_string((const word *)description->player_names[i], name_buffer, 32);
			score = description->player_scores[i];
			team = description->player_teams[i];
			appearance = description->player_appearances[i];
		}
		else
		{
			memset(&identifier, 0, sizeof(identifier));
			memset(name_buffer, 0, sizeof(name_buffer));
			memset(&appearance, 0, sizeof(appearance));
		}
		bitstream_write_buffer(stream, &identifier, 96);
		bitstream_write_buffer(stream, name_buffer, 256);
		bitstream_write_number(stream, score, 32);
		stream_write_checked(stream, team + 1, 5);
		player_appearance_encode(stream, &appearance);
	}
	stream_write_checked(stream, description->team_mask, 8);
	dword sent_mask = description->team_mask;
	stream_write_checked(stream, sent_mask, 8);
	for (long team = 0; team < k_session_description_maximum_teams; team++)
	{
		dword score = 0;
		if (description->team_mask & (1 << team)) score = description->team_scores[team];
		if (sent_mask & (1 << team)) bitstream_write_number(stream, score, 32);
	}
	stream_write_bit(stream, description->optional_data_present);
	if (description->optional_data_present) bitstream_write_buffer(stream, description->optional_data, 96);
}

/* A probe reply supplies a byte count. The description can end partway through its last byte. */
// @retail 0x7c530
bool session_description_decode_buffer(long size, const byte *data, void *description)
{
	bool result = false;
	if (size > 0 && data)
	{
		s_bitstream stream;
		stream.byte_alignment = 1;
		stream_set_buffer(&stream, data, size);
		bitstream_begin_reading(&stream);
		result = session_description_decode(&stream, description);
		if (result && (stream.bit_position > (stream.size_in_bytes << 3) || stream.error))
			result = false;
	}
	return result;
}
