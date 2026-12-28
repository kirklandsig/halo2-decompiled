// @flags /O2 /Ob1 /Gr
/* The host packs the session description into a bit stream for the browser.
   Start at session_description_encode for the host, session_description_decode for a search reply
   or session_description_decode_buffer for a probe reply. The reader checks the session settings,
   slot counts and roster size. */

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
#include "network_session_messages.h"
#include "session_states.h"
#include "game_loop.h"
#include "port_differences.h"

/* Field widths specific to the browser description. Its party purpose takes three bits,
   whereas a session settings message uses k_party_purpose_bits. */
enum
{
	k_session_kind_bits = 2,
	k_description_party_purpose_bits = 3,
	k_manager_state_bits = 4,
	k_clock_kind_bits = 2,
	k_description_team_bits = 5,           /* a team plus one */
	k_session_team_mask_bits = k_session_description_maximum_teams,
	k_optional_data_bits = k_session_description_optional_bytes * k_stream_bits_per_byte,

	k_description_name_bytes = 32          /* a UTF-8 name field, always sent whole */
};

/* Returns true if the session settings, slot counts, roster size and team mask of a listing are in range.
   Each public or private slot count has its own limit of 16. The check does not add them together. */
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
	if (description->protocol < 0 || description->protocol >= k_network_session_protocol + 1)
	{
		return false;
	}
	if (description->build != NONE && (description->build <= 0 || description->build > k_session_description_maximum_build))
	{
		return false;
	}
	/* The original repeats the upper bound check on build, leaving compatible_build without one. */
	if (description->compatible_build != NONE &&
		(description->compatible_build <= 0 || description->build > k_session_description_maximum_build))
	{
		return false;
	}
	if (description->network_type < 0 || description->network_type >= k_network_session_type_count)
	{
		return false;
	}
	if (description->session_kind < 0 || description->session_kind >= k_network_session_kind_count)
	{
		return false;
	}
	if (description->privacy < 0 || description->privacy >= k_network_session_privacy_count)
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
	if (description->party_purpose < 0 || description->party_purpose >= k_session_description_party_purpose_limit)
	{
		return false;
	}
	if (description->state < 0 || description->state >= k_session_manager_state_count)
	{
		return false;
	}
	// The clock reports time played or time left. Its value must be nonnegative even when no clock runs.
	if (description->clock_kind < 0 || description->clock_kind >= k_session_clock_kind_count)
	{
		return false;
	}
	if (description->clock_seconds < 0)
	{
		return false;
	}
	// The browser checks roster size independently of occupied slots.
	if (description->player_count < 0 || description->player_count > k_session_description_maximum_players)
	{
		return false;
	}
	if (description->team_mask & ~(dword)((1 << k_session_description_maximum_teams) - 1))
	{
		return false;
	}
	if (description->difficulty != NONE &&
		(description->difficulty < 0 || description->difficulty >= _game_difficulty_legendary + 1))
	{
		return false;
	}

	return true;
}

/* Reads the session listing from a search or probe reply and returns true if the counts and
   session description pass their checks and the stream does not overflow.
   The stream holds the player count twice and the team mask twice. The first of each says what to keep.
   The second says what the stream carries, and so what to read.
   The second count must cover the first, but the masks can differ.
   Scores missing from the second mask stay untouched. The decoder ignores the appearance check. */
// @retail 0x7c110
bool __stdcall session_description_decode(s_bitstream *stream, void *description_data)
{
	s_session_description *description = (s_session_description *)description_data;
	description->version = (word)bitstream_read_number(stream, k_description_version_bits);
	description->unlisted = (short)bitstream_read_number(stream, k_description_local_key_bits);
	description->protocol = bitstream_read_number(stream, k_description_protocol_bits);
	description->build = bitstream_read_number(stream, k_description_build_bits) - 1;
	description->compatible_build = bitstream_read_number(stream, k_description_build_bits) - 1;
	description->network_type = (short)bitstream_read_number(stream, k_network_type_bits);
	description->session_kind = (short)bitstream_read_number(stream, k_session_kind_bits);
	description->privacy = (short)bitstream_read_number(stream, k_privacy_bits);
	char name[k_description_name_bytes];
	bitstream_read_buffer(stream, name, k_description_name_bytes * k_stream_bits_per_byte);
	// The PC port rejects a name field whose last byte is nonzero, even if the name ends earlier.
	// The console skips this check. Without a terminator, the conversion reads past the 32 bytes.
	PORT_RETURN_IF(name[k_description_name_bytes - 1], false);
	utf8_string_to_utf16_string(name, (word *)description->name, k_session_description_name_length);
	// The browser gets the host's address and key for joining.
	bitstream_read_buffer(stream, &description->session_id, k_session_id_bits);
	bitstream_read_buffer(stream, &description->key, k_session_key_bits);
	bitstream_read_buffer(stream, &description->host_address, k_member_identity_bits);
	description->public_open = (short)bitstream_read_number(stream, k_session_count_bits);
	description->private_open = (short)bitstream_read_number(stream, k_session_count_bits);
	description->public_used = (short)bitstream_read_number(stream, k_session_count_bits);
	description->private_used = (short)bitstream_read_number(stream, k_session_count_bits);
	description->party_purpose = (short)bitstream_read_number(stream, k_description_party_purpose_bits);
	description->state = (short)bitstream_read_number(stream, k_manager_state_bits);
	description->engine_type = bitstream_read_number(stream, k_engine_type_bits);
	description->campaign_id = bitstream_read_number(stream, k_long_bits);
	description->difficulty = bitstream_read_number(stream, k_difficulty_bits) - 1;
	description->map_id = bitstream_read_number(stream, k_long_bits);
	description->teams = bitstream_read_flag(stream);
	description->clock_kind = bitstream_read_number(stream, k_clock_kind_bits);
	description->clock_seconds = bitstream_read_number(stream, k_long_bits);
	// The decoder reads past extra players to reach team scores.
	description->player_count = (short)bitstream_read_number(stream, k_session_count_bits);
	bool valid = description->player_count >= 0 && description->player_count <= k_session_description_maximum_players;
	long sent_player_count = bitstream_read_number(stream, k_session_count_bits);
	valid = valid && sent_player_count >= description->player_count && sent_player_count <= k_session_description_maximum_players;
	if (sent_player_count < description->player_count)
		sent_player_count = description->player_count;
	else if (sent_player_count > k_session_description_maximum_players)
		sent_player_count = k_session_description_maximum_players;
	for (long i = 0; valid && i < sent_player_count; i++)
	{
		s_session_player_identifier identifier;
		char name_buffer[k_description_name_bytes];
		s_player_appearance appearance;
		bitstream_read_buffer(stream, &identifier, k_user_id_bits);
		bitstream_read_buffer(stream, name_buffer, k_description_name_bytes * k_stream_bits_per_byte);
		PORT_RETURN_IF(name_buffer[k_description_name_bytes - 1], false);
		long score = bitstream_read_number(stream, k_long_bits);
		long team = bitstream_read_number(stream, k_description_team_bits);
		player_appearance_decode(stream, &appearance);
		if (i < description->player_count)
		{
			description->player_id_list[i] = identifier;
			utf8_string_to_utf16_string(name_buffer, (word *)description->player_names[i], k_session_description_name_length);
			description->player_scores[i] = score;
			description->player_teams[i] = (short)(team - 1);
			description->player_appearances[i] = appearance;
		}
	}
	// The browser keeps scores only for teams in both masks.
	description->team_mask = bitstream_read_number(stream, k_session_team_mask_bits);
	dword sent_mask = bitstream_read_number(stream, k_session_team_mask_bits);
	for (long team = 0; team < k_session_description_maximum_teams; team++)
	{
		if (sent_mask & (1 << team))
		{
			long score = bitstream_read_number(stream, k_long_bits);
			if (description->team_mask & (1 << team))
				description->team_scores[team] = score;
		}
	}
	description->optional_data_present = stream_read_bit(stream);
	if (description->optional_data_present)
		bitstream_read_buffer(stream, description->optional_data, k_optional_data_bits);
	else
		memset(description->optional_data, 0, sizeof(description->optional_data));
	if (valid && !stream_overflowed(stream) && session_description_valid(description))
		return true;
	return false;
}

/* Writes the browser's listing of a session to a bit stream. It sends the player count twice and the
   team mask twice, with the same value each time. The branch that clears an extra player never runs. Names occupy 32 UTF-8 bytes each. Adding one to the build numbers,
   difficulty and team indices encodes NONE as zero. */
// @retail 0x7ba10
void __stdcall session_description_encode(s_bitstream *stream, void *description_data)
{
	const s_session_description *description = (const s_session_description *)description_data;
	char name[k_description_name_bytes];
	// The reply sends all 32 bytes. The original leaves behind the end of the name what the stack held.
	PORT_ONLY(memset(name, 0, sizeof(name));)
	utf16_string_to_utf8_string((const word *)description->name, name, sizeof(name));

	/* Which kind of session it is, and how to reach it. */
	stream_write_checked(stream, description->version, k_description_version_bits);
	stream_write_checked(stream, description->unlisted, k_description_local_key_bits);
	stream_write_checked(stream, description->protocol, k_description_protocol_bits);
	stream_write_checked(stream, description->build + 1, k_description_build_bits);
	stream_write_checked(stream, description->compatible_build + 1, k_description_build_bits);
	stream_write_checked(stream, description->network_type, k_network_type_bits);
	stream_write_checked(stream, description->session_kind, k_session_kind_bits);
	stream_write_checked(stream, description->privacy, k_privacy_bits);
	bitstream_write_buffer(stream, name, k_description_name_bytes * k_stream_bits_per_byte);
	bitstream_write_buffer(stream, &description->session_id, k_session_id_bits);
	bitstream_write_buffer(stream, &description->key, k_session_key_bits);
	bitstream_write_buffer(stream, &description->host_address, k_member_identity_bits);

	/* Its room for players, and what it plays. */
	stream_write_checked(stream, description->public_open, k_session_count_bits);
	stream_write_checked(stream, description->private_open, k_session_count_bits);
	stream_write_checked(stream, description->public_used, k_session_count_bits);
	stream_write_checked(stream, description->private_used, k_session_count_bits);
	stream_write_checked(stream, description->party_purpose, k_description_party_purpose_bits);
	stream_write_checked(stream, description->state, k_manager_state_bits);
	stream_write_checked(stream, description->engine_type, k_engine_type_bits);
	bitstream_write_number(stream, description->campaign_id, k_long_bits);
	stream_write_checked(stream, description->difficulty + 1, k_difficulty_bits);
	bitstream_write_number(stream, description->map_id, k_long_bits);
	stream_write_bit(stream, description->teams);
	stream_write_checked(stream, description->clock_kind, k_clock_kind_bits);
	bitstream_write_number(stream, description->clock_seconds, k_long_bits);

	/* The players. */
	stream_write_checked(stream, description->player_count, k_session_count_bits);
	long sent_player_count = description->player_count;
	stream_write_checked(stream, sent_player_count, k_session_count_bits);
	for (long i = 0; i < sent_player_count; i++)
	{
		s_session_player_identifier identifier;
		s_player_appearance appearance;
		char name_buffer[k_description_name_bytes];
		long score = 0;
		short team = NONE;
		if (i < description->player_count)
		{
			identifier = description->player_id_list[i];
			// All 32 bytes of this name go out too. On the console, the bytes past the end of the UTF-8 text
			// are left over from the wide name copied in first. The PC version clears the buffer.
			PORT_OR_CONSOLE(memset(name_buffer, 0, sizeof(name_buffer)),
				memcpy(name_buffer, description->player_names[i], sizeof(name_buffer)));
			utf16_string_to_utf8_string((const word *)description->player_names[i], name_buffer, sizeof(name_buffer));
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
		bitstream_write_buffer(stream, &identifier, k_user_id_bits);
		bitstream_write_buffer(stream, name_buffer, k_description_name_bytes * k_stream_bits_per_byte);
		bitstream_write_number(stream, score, k_long_bits);
		stream_write_checked(stream, team + 1, k_description_team_bits);
		player_appearance_encode(stream, &appearance);
	}

	/* The teams with their scores. */
	stream_write_checked(stream, description->team_mask, k_session_team_mask_bits);
	dword sent_mask = description->team_mask;
	stream_write_checked(stream, sent_mask, k_session_team_mask_bits);
	for (long team = 0; team < k_session_description_maximum_teams; team++)
	{
		dword score = 0;
		if (description->team_mask & (1 << team))
			score = description->team_scores[team];
		if (sent_mask & (1 << team))
			bitstream_write_number(stream, score, k_long_bits);
	}

	stream_write_bit(stream, description->optional_data_present);
	if (description->optional_data_present)
		bitstream_write_buffer(stream, description->optional_data, k_optional_data_bits);
}

/* Reads a session description from a probe reply and returns true if it passes its checks and ends
   within the reply. It can end partway through the last byte or earlier. */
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
		if (result && (stream.bit_position > (stream.size_in_bytes << k_bits_per_byte_shift) || stream.error))
			result = false;
	}
	return result;
}
