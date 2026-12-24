// @flags /O2 /arch:SSE /Gr
/* How the state that all multiplayer engines share goes over the network, as a part of the entity that
   holds the state of the match (game_engine_entity_definitions.cpp). Five bits select the parts to send.
   Bit 0 selects the teams, 1 the state of the round, 2 the end of the game, 3 the round
   number, 4 the round timer. */

#include "base_definitions.h"
#include "bitstream.h"
#include "flags_writer.h"
#include "game_engine_globals_update.h"
#include <string.h>

unsigned long string_length_limited(char const *string, unsigned long size);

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

/* Writes the names of the parts of an update into a text. The original tests the bit numbers 1 to 4 as if
   they were masks, so the names do not fit the parts, and the teams are never named. */
// @retail 0xa49b0
void game_engine_globals_describe_update(c_game_engine_entity_definition const *definition, dword const *flags,
	unsigned long size, char *buffer)
{
	dword update_flags = *flags;
	string_copy_bounded(buffer, "", size);
	if (update_flags & 1)
		string_append_bounded(buffer, "current-state:", size);
	if (update_flags & 2)
		string_append_bounded(buffer, "game-finished:", size);
	if (update_flags & 3)
		string_append_bounded(buffer, "current-round:", size);
	if (update_flags & 4)
		string_append_bounded(buffer, "round-timer:", size);
}

/* Writes the requested parts that fit and adds the bits of those written to written. reserve_bits must stay
   free after them. Returns false if there is no room for the update at all. */
// @retail 0xa4ab0
bool game_engine_globals_write_update(c_game_engine_entity_definition const *definition, long reserve_bits, dword requested, dword *written,
	s_game_engine_globals_update const *update, s_bitstream *stream)
{
	bool update_space_available = false;
	s_flags_writer writer;
	flags_writer_initialize(&writer, stream, 0, 5, requested, reserve_bits);
	if (writer.space)
	{
		if (flags_writer_begin(&writer, 0, "team-mapping-exists"))
		{
			stream_write_checked(stream, update->team_mapping0, 8);
			stream_write_checked(stream, update->team_mask, 9);
			stream_write_checked(stream, update->selectable_teams, 8);
			stream_write_checked(stream, update->playing_teams, 8);
			stream_write_checked(stream, update->teams_ever_present, 8);
			for (long i = 0; i < 9; i++)
			{
				if (update->team_mask & (1 << i))
					stream_write_checked(stream, update->team_indices[i], 4);
			}
		}
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 1, "current-state-exists"))
			stream_write_checked(stream, update->round_state, 2);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 2, "game-finished-exists"))
			stream_write_bit(stream, update->game_finished);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 3, "current-round-exists"))
			stream_write_checked(stream, update->current_round, 5);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, 4, "round-timer-exists"))
			/* Adding one encodes NONE as zero in the unsigned field. */
			stream_write_checked(stream, update->round_timer + 1, 16);
		flags_writer_end(&writer);
		*written |= writer.written;
		update_space_available = true;
	}
	return update_space_available;
}

/* Reads an update and adds the bits of the parts it held to read. Returns false if its teams cannot be right:
   teams that play must have been present, teams that were present must be selectable and those must be in the
   first mask, and each designator in team_mask needs a team from 0 to 7. */
// @retail 0xa4e20
bool game_engine_globals_read_update(c_game_engine_entity_definition const *definition, s_game_engine_globals_update *update, s_bitstream *stream, dword *read)
{
	dword mask = 0;
	bool valid = true;
	bool *valid_reference = &valid;
	if (bitstream_read_flag(stream))
	{
		update->team_mapping0 = (word)bitstream_read_number(stream, 8);
		update->team_mask = (word)bitstream_read_number(stream, 9);
		update->selectable_teams = (word)bitstream_read_number(stream, 8);
		update->playing_teams = (word)bitstream_read_number(stream, 8);
		update->teams_ever_present = (word)bitstream_read_number(stream, 8);
		if (!(update->selectable_teams & ~update->team_mapping0) &&
			!(update->teams_ever_present & ~update->selectable_teams) &&
			!(update->playing_teams & ~update->teams_ever_present))
		{
			valid = true;
		}
		else
		{
			valid = false;
		}
		for (long i = 0; valid && i < 9; i++)
		{
			if (update->team_mask & (1 << i))
			{
				update->team_indices[i] = (short)bitstream_read_number(stream, 4);
				if (valid && update->team_indices[i] >= 0 && update->team_indices[i] < 8)
					valid = true;
				else
					valid = false;
			}
			else
			{
				update->team_indices[i] = NONE;
			}
		}
		mask = 1;
	}
	if (stream_read_bit(stream))
	{
		update->round_state = (byte)bitstream_read_number(stream, 2);
		mask |= 2;
	}
	/* The presence bit and optional game_finished bit are read this way to match the original's code. */
	long end = stream->size_in_bytes << 3;
	long position = stream->bit_position;
	bool present = false;
	if (position <= end)
		present = (stream->data[position / 8] & (1 << (position % 8))) != 0;
	stream->bit_position = position + 1;
	if (present)
	{
		position = stream->bit_position;
		bool finished = false;
		if (position <= end)
			finished = (stream->data[position / 8] & (1 << (position % 8))) != 0;
		stream->bit_position = position + 1;
		update->game_finished = finished;
		mask |= 4;
	}
	if (stream_read_bit(stream))
	{
		update->current_round = (short)bitstream_read_number(stream, 5);
		mask |= 8;
	}
	if (stream_read_bit(stream))
	{
		update->round_timer = (short)(bitstream_read_number(stream, 16) - 1);
		mask |= 0x10;
	}
	*read |= mask;
	return *valid_reference;
}
