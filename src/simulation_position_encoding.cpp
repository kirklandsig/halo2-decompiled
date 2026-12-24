// @flags /O2 /arch:SSE /Gr
/* Positions in the messages of the simulation, each axis as a number of the given bits that is spread over
   the bounds of the world, or over -10 to 10 for a relative position. The list of the machines in a game is
   written and read here too. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "bitstream.h"
#include <string.h>

/* src/motion_smoothing.cpp */
void real3_quantize_in_bounds(real const *in, real_bounds const *ranges, long bits, long *out);
void real3_dequantize_in_bounds(real const *ranges, long bits, real *out, long const *in);

/* src/bitstream_reading_and_writing.cpp */
void bitstream_write_number(s_bitstream *stream, dword value, long count);
dword bitstream_read_number(s_bitstream *stream, long count);

/* src/structure_cluster_portals.cpp */
struct s_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);
extern s_bsp3d *g_structure_bsp3d;

/* the world's bounds, as the quantization reads them */
struct s_world_bounds_view
{
	byte unknown00[0x34];
	real_bounds bounds[3];
};

/* the leaf of the world that a point is in, or NONE when it is outside the world */
static inline long world_leaf(real const *point)
{
	return bsp3d_find_leaf(g_structure_bsp3d, 0, (point3f *)point);
}

/* the range of a relative position on each axis */
const real_bounds g_simulation_relative_position_bounds_table[3] = { { -10.0f, 10.0f }, { -10.0f, 10.0f }, { -10.0f, 10.0f } };

/* the steps tried, at most one unit on each axis, when a quantized position is outside the world */
long g_simulation_position_nudge_table[14][3] =
{
	{ 0, 0, 1 },
	{ 1, 1, 1 },
	{ -1, 1, 1 },
	{ 1, -1, 1 },
	{ -1, -1, 1 },
	{ 1, 1, -1 },
	{ -1, 1, -1 },
	{ 1, -1, -1 },
	{ -1, -1, -1 },
	{ 1, 0, 0 },
	{ 0, 1, 0 },
	{ -1, 0, 0 },
	{ 0, -1, 0 },
	{ 0, 0, -1 },
};

/* Moves a quantized position by one step; false if it does not stay in the range of its bits. */
static __forceinline bool quantized_step(long *candidate, long const *quantized, long const *step, long bits)
{
	for (long axis = 0; axis < 3; axis++)
	{
		candidate[axis] = quantized[axis] + step[axis];
		if (candidate[axis] < 0 || candidate[axis] >= (1 << bits))
			return false;
	}
	return true;
}

/* Writes a position in the world. The loss of precision can put a point near a wall outside the world. With
   keep_inside, the first neighbour in g_simulation_position_nudge_table that is inside is written instead. */
// @retail 0x86d20
void simulation_write_position(s_bitstream *stream, real const *position, long bits, bool keep_inside)
{
	s_world_bounds_view *world = (s_world_bounds_view *)g_loaded_level_section;
	long quantized[3];
	real3_quantize_in_bounds(position, world->bounds, bits, quantized);
	if (keep_inside)
	{
		real dequantized[3];
		real3_dequantize_in_bounds((real const *)world->bounds, bits, dequantized, quantized);
		if (world_leaf(dequantized) == NONE && world_leaf(position) != NONE)
		{
			for (long step = 0; step < sizeof(g_simulation_position_nudge_table) / sizeof(g_simulation_position_nudge_table[0]); step++)
			{
				long candidate[3];
				if (quantized_step(candidate, quantized, g_simulation_position_nudge_table[step], bits))
				{
					real3_dequantize_in_bounds((real const *)world->bounds, bits, dequantized, candidate);
					if (world_leaf(dequantized) != NONE)
					{
						quantized[0] = candidate[0];
						quantized[1] = candidate[1];
						quantized[2] = candidate[2];
						break;
					}
				}
			}
		}
	}
	for (long i = 0; i < 3; i++)
		bitstream_write_number(stream, quantized[i], bits);
}

/* Reads a position in the world. */
// @retail 0x86e40
void simulation_read_position(s_bitstream *stream, real *position, long bits)
{
	s_world_bounds_view *world = (s_world_bounds_view *)g_loaded_level_section;
	long quantized[3];
	for (long i = 0; i < 3; i++)
		quantized[i] = bitstream_read_number(stream, bits);
	real3_dequantize_in_bounds((real const *)world->bounds, bits, position, quantized);
}

/* Tells whether two positions in the world differ by at most one unit on each axis when quantized. */
// @retail 0x86e90
byte simulation_positions_close(long bits, real const *a, real const *b)
{
	s_world_bounds_view *world = (s_world_bounds_view *)g_loaded_level_section;
	long quantized_a[3];
	long quantized_b[3];
	real3_quantize_in_bounds(a, world->bounds, bits, quantized_a);
	real3_quantize_in_bounds(b, world->bounds, bits, quantized_b);
	if (abs(quantized_a[0] - quantized_b[0]) > 1 || abs(quantized_a[1] - quantized_b[1]) > 1 || abs(quantized_a[2] - quantized_b[2]) > 1)
		return false;
	return true;
}

/* Writes a position relative to a point that the reader knows; each axis is limited to -10 to 10. */
// @retail 0x86f10
void simulation_write_relative_position(s_bitstream *stream, long bits, real const *position)
{
	long quantized[3];
	real3_quantize_in_bounds(position, g_simulation_relative_position_bounds_table, bits, quantized);
	for (long i = 0; i < 3; i++)
		bitstream_write_number(stream, quantized[i], bits);
}

/* Reads a position that simulation_write_relative_position wrote. */
// @retail 0x86f50
void simulation_read_relative_position(s_bitstream *stream, long bits, real *position)
{
	long quantized[3];
	for (long i = 0; i < 3; i++)
		quantized[i] = bitstream_read_number(stream, bits);
	real3_dequantize_in_bounds((real const *)g_simulation_relative_position_bounds_table, bits, position, quantized);
}

/* the machines of a game: a mask of those present and their addresses */
struct s_simulation_machine_list
{
	dword mask;
	byte addresses[16][6];
};

/* Writes the machines of a game: the mask, then the addresses of those present. */
// @retail 0x87c00
void simulation_write_machines(s_bitstream *stream, s_simulation_machine_list const *machines)
{
	stream_write_checked(stream, machines->mask, 16);
	for (long i = 0; i < 16; i++)
	{
		if (machines->mask & (1 << i))
			bitstream_write_buffer(stream, machines->addresses[i], 48);
	}
}

/* Reads the machines of a game; false when the stream ran out. */
// @retail 0x87c80
bool simulation_read_machines(s_bitstream *stream, s_simulation_machine_list *machines)
{
	machines->mask = bitstream_read_number(stream, 16);
	for (long i = 0; i < 16; i++)
	{
		if (machines->mask & (1 << i))
			bitstream_read_buffer(stream, machines->addresses[i], 48);
		else
			memset(machines->addresses[i], 0, sizeof(machines->addresses[i]));
	}
	if (!stream_overflowed(stream))
		return true;
	return false;
}
