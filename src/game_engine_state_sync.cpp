// @flags /O2 /arch:SSE /Gr
// Reads, writes and describes network updates to the match settings shared by all multiplayer game types.
// The match entity can send the team mapping, round state, game finish flag, round number and round timer
// independently. In front of each, a presence bit tells whether it follows.

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_shared_rules.h"
#include "bitstream.h"
#include "flags_writer.h"
#include "game_engine_globals_update.h"
#include <string.h>
#include "game_engine_state_sync.h"
#include "string_length_limited.h"

enum
{
	k_team_index_bits = 4,
	k_round_state_bits = 2,
	k_round_number_bits = 5,
	k_round_timer_bits = 16
};

static inline char *string_copy_bounded(char *destination, char const *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
	return destination;
}

static inline char *string_append_bounded(char *destination, char const *source, unsigned long size)
{
	unsigned long length = string_length_limited(destination, size);
	strncpy(destination + length, source, size - length);
	destination[size - 1] = 0;
	return destination;
}

// Writes the names of the selected update fields into the buffer. Tests bit numbers as masks, so the labels
// can disagree with the packet and never include the team mapping.
// @retail 0xa49b0
void game_engine_globals_describe_update(c_game_engine_entity_definition const *definition, dword const *flags,
	unsigned long size, char *buffer)
{
	dword update_flags = *flags;
	string_copy_bounded(buffer, "", size);
	if (update_flags & _match_round_state_bit)
		string_append_bounded(buffer, "current-state:", size);
	if (update_flags & _match_finished_bit)
		string_append_bounded(buffer, "game-finished:", size);
	if (update_flags & _match_round_number_bit)
		string_append_bounded(buffer, "current-round:", size);
	if (update_flags & _match_round_timer_bit)
		string_append_bounded(buffer, "round-timer:", size);
}

// Writes the requested settings that fit and returns true if the presence bits and reserve_bits fit.
// A true result can leave out requested settings. The function adds the flags of the settings it writes
// to *written. Each field must leave one extra bit free beyond the remaining presence bits and reserve_bits.
// @retail 0xa4ab0
bool game_engine_globals_write_update(c_game_engine_entity_definition const *definition, long reserve_bits,
	dword requested, dword *written, s_game_engine_globals_update const *update, s_bitstream *stream)
{
	bool update_space_available = false;
	s_flags_writer writer;
	flags_writer_initialize(&writer, stream, _match_teams_bit, k_match_update_field_count, requested, reserve_bits);
	if (writer.space)
	{
		if (flags_writer_begin(&writer, _match_teams_bit, "team-mapping-exists"))
		{
			stream_write_checked(stream, update->teams_in_play, k_variant_team_limit);
			stream_write_checked(stream, update->assigned_bases, s_game_engine_globals::k_team_designator_count);
			stream_write_checked(stream, update->selectable_teams, k_variant_team_limit);
			stream_write_checked(stream, update->playing_teams, k_variant_team_limit);
			stream_write_checked(stream, update->participating_teams, k_variant_team_limit);
			for (long designator = 0; designator < s_game_engine_globals::k_team_designator_count; designator++)
			{
				if (update->assigned_bases & (1 << designator))
					stream_write_checked(stream, update->team_designators[designator], k_team_index_bits);
			}
		}
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, _match_round_state_bit, "current-state-exists"))
			stream_write_checked(stream, update->round_state, k_round_state_bits);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, _match_finished_bit, "game-finished-exists"))
			stream_write_bit(stream, update->game_finished);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, _match_round_number_bit, "current-round-exists"))
			stream_write_checked(stream, update->current_round, k_round_number_bits);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, _match_round_timer_bit, "round-timer-exists"))
			/* Adding one encodes NONE as zero in the unsigned field. */
			stream_write_checked(stream, update->round_timer + 1, k_round_timer_bits);
		flags_writer_end(&writer);
		*written |= writer.written;
		update_space_available = true;
	}
	return update_space_available;
}

// Reads the match settings and returns true if the team mapping is absent or passes its checks.
// Adds the flags of the fields present to *read. An invalid mapping stops the team index loop.
// Reading continues without skipping any unread team indices, and the function returns false.
// @retail 0xa4e20
bool game_engine_globals_read_update(c_game_engine_entity_definition const *definition,
	s_game_engine_globals_update *update, s_bitstream *stream, dword *read)
{
	dword mask = 0;
	bool valid = true;
	// Taking the address of valid keeps it on the stack through the remaining reads to match the original's code.
	bool *valid_reference = &valid;

	// Check that playing_teams fits in participating_teams, that in selectable_teams, and that in teams_in_play.
	if (bitstream_read_flag(stream))
	{
		update->teams_in_play = (word)bitstream_read_number(stream, k_variant_team_limit);
		update->assigned_bases = (word)bitstream_read_number(stream, s_game_engine_globals::k_team_designator_count);
		update->selectable_teams = (word)bitstream_read_number(stream, k_variant_team_limit);
		update->playing_teams = (word)bitstream_read_number(stream, k_variant_team_limit);
		update->participating_teams = (word)bitstream_read_number(stream, k_variant_team_limit);
		if (!(update->selectable_teams & ~update->teams_in_play) &&
			!(update->participating_teams & ~update->selectable_teams) &&
			!(update->playing_teams & ~update->participating_teams))
		{
			valid = true;
		}
		else
		{
			valid = false;
		}

		// Only assigned bases have a team index in the packet.
		for (long designator = 0; valid && designator < s_game_engine_globals::k_team_designator_count; designator++)
		{
			if (update->assigned_bases & (1 << designator))
			{
				update->team_designators[designator] = (short)bitstream_read_number(stream, k_team_index_bits);
				if (valid && update->team_designators[designator] >= 0 && update->team_designators[designator] < k_variant_team_limit)
					valid = true;
				else
					valid = false;
			}
			else
			{
				update->team_designators[designator] = NONE;
			}
		}
		mask = 1 << (long)_match_teams_bit;
	}

	// A round can end while the match continues.
	if (stream_read_bit(stream))
	{
		update->round_state = (byte)bitstream_read_number(stream, k_round_state_bits);
		mask |= 1 << (long)_match_round_state_bit;
	}

	// The presence bit and optional game_finished bit are read this way to match the original's code. As in
	// stream_read_bit, the console's test lets the first bit past the end of the data through. With GAME_BUILD
	// that bit is false like all others past the end.
	long end = stream->size_in_bytes << (long)k_bits_per_byte_shift;
#if GAME_BUILD /* The bit at the limit is the first behind the data. */
	end--;
#endif
	long position = stream->bit_position;
	bool present = false;
	if (position <= end)
		present = (stream->data[position / k_stream_bits_per_byte] & (1 << (position % k_stream_bits_per_byte))) != 0;
	stream->bit_position = position + 1;
	if (present)
	{
		position = stream->bit_position;
		bool finished = false;
		if (position <= end)
			finished = (stream->data[position / k_stream_bits_per_byte] & (1 << (position % k_stream_bits_per_byte))) != 0;
		stream->bit_position = position + 1;
		update->game_finished = finished;
		mask |= 1 << (long)_match_finished_bit;
	}

	// The round number and clock can change independently. Undo the clock bias for NONE.
	if (stream_read_bit(stream))
	{
		update->current_round = (short)bitstream_read_number(stream, k_round_number_bits);
		mask |= 1 << (long)_match_round_number_bit;
	}
	if (stream_read_bit(stream))
	{
		update->round_timer = (short)(bitstream_read_number(stream, k_round_timer_bits) - 1);
		mask |= 1 << (long)_match_round_timer_bit;
	}
	*read |= mask;
	return *valid_reference;
}
