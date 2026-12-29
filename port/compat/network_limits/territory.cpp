// Tests how the game reads the state that the host sends in Territories. Four bits can name territory 14,
// but a map has only eight territories. Also checks that the reader stops reading memory when the message
// ends partway through the fields shared by all game types.
// @with src/base/bitstream_reading_and_writing.cpp src/network/simulation/game_engine_state_sync.cpp

#include "../../../src/network/simulation/game_engine_entity_definitions.cpp"
#include "limits.h"

static s_territories_globals_update update;

static void start_reading(s_bitstream *stream, unsigned char *data, long size, long position)
{
	stream_set_buffer(stream, data, size);
	stream->mode = _bitstream_mode_reading;
	stream->bit_position = position;
}

/* Writes the state of one player who is at this territory, and tells whether the game takes it. */
static bool takes(long territory)
{
	enum { HOLDERS_FLAG_BITS = 1 };
	static c_territories_globals_entity_definition definition;
	unsigned char packet[64];
	s_bitstream stream;
	dword flags;

	memset(packet, 0, sizeof(packet));
	stream_set_buffer(&stream, packet, sizeof(packet));
	stream.mode = _bitstream_mode_writing;
	stream.bit_position = k_match_update_field_count + HOLDERS_FLAG_BITS;  /* Skip the absent fields. */
	stream_write_bit(&stream, true);  /* Player 0 has an update. */
	bitstream_write_number(&stream, territory + 1, k_territory_index_bits);
	start_reading(&stream, packet, sizeof(packet), 0);
	return definition.read_update(0, &flags, sizeof(update), &update, &stream) &&
		update.current_territory[0] == territory;
}

static void port_test(void)
{
	enum { BYTES = 8, LAST_TERRITORY_INDEX = (1 << k_territory_index_bits) - 2 };
	s_bitstream stream;
	dword read = 0;

	limit_check(takes(NONE) && takes(0) && takes(k_maximum_territories - 1), "a player at one of the eight, or at none, is taken");
	limit_check(!takes(k_maximum_territories), "one at a ninth is refused");
	limit_check(!takes(LAST_TERRITORY_INDEX), "one at the last that the bits can name is refused");

	/* The message ends after two zero bits that say the teams and round state are absent.
	   The next bit would say whether a flag follows that tells us if the game has finished. */
	start_reading(&stream, memory_before_a_wall(BYTES), BYTES, BYTES * k_stream_bits_per_byte - 2);
	game_engine_globals_read_update(0, &update.globals, &stream, &read);
	limit_check(read == 0, "the reader finds no more fields past the end of a truncated message");
}
