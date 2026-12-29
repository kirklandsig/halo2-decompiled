// @flags /O2 /arch:SSE /Gr
/* Writes and reads positions and the list of machines in simulation messages. Each coordinate is rounded to one of the evenly
   spaced values that its number of bits can tell apart between two bounds. One step is the distance between two of these
   values, and a quantized position counts the steps from the lower bound on each axis. World positions use the level bounds
   and relative positions use -10 to 10 on each axis.
   Start at simulation_write_position. The machine list uses a 16-bit mask followed by one six-byte address per set bit. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "bitstream.h"
#include <string.h>
#include "simulation_position_encoding.h"
#include "real_quantization.h"
#include "structure_cluster_portals.h"
#include "structure_location.h"
#include "simulation_world_and_updates.h"
#include "network_session_messages.h"

enum { k_position_axis_count = 3 };
#define k_relative_position_limit 10.0f

/* Finds the leaf of the world, a part of the space inside the level, that a point is in. NONE when it is outside the world. */
static inline long world_leaf(real const *point)
{
	return bsp3d_find_leaf(g_structure_bsp3d, 0, (point3f *)point);
}

/* the range of a relative position on each axis */
const real_bounds g_simulation_relative_position_bounds_table[k_position_axis_count] =
{
	{ -k_relative_position_limit, k_relative_position_limit },
	{ -k_relative_position_limit, k_relative_position_limit },
	{ -k_relative_position_limit, k_relative_position_limit }
};

/* The neighbors that simulation_write_position tries for a rounded position outside the world, in this order. Each offset
   moves at most one step per axis. The search tries straight up first. */
long g_simulation_position_nudge_table[][k_position_axis_count] =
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

/* Computes a neighboring position and returns true if its three coordinates each fit in the given number of bits.
   It adds the supplied step to each coordinate of quantized and stores the sums in candidate. Nothing goes to the
   stream, and quantized stays unchanged.
   On failure it stops at the first coordinate that does not fit, so candidate can be incomplete. */
static __forceinline bool quantized_step(long *candidate, long const *quantized, long const *step, long bits)
{
	for (long axis = 0; axis < k_position_axis_count; axis++)
	{
		candidate[axis] = quantized[axis] + step[axis];
		if (candidate[axis] < 0 || candidate[axis] >= (1 << bits))
			return false;
	}
	return true;
}

/* Writes a world position, each coordinate as the number of steps from the lower bound of the loaded level section. A
   coordinate outside the bounds is moved to the nearer one.
   Rounding can move a point from inside the world to outside it. With keep_inside, that triggers a search for the first
   interior neighbor in g_simulation_position_nudge_table. If none fits, the original rounded
   position is sent. Points already outside the world skip the search. */
// @retail 0x86d20
void simulation_write_position(s_bitstream *stream, real const *position, long bits, bool keep_inside)
{
	s_structure_bsp_tag *world = g_loaded_level_section;
	long quantized[k_position_axis_count];
	real3_quantize_in_bounds(position, world->bounds, bits, quantized);
	if (keep_inside)
	{
		real dequantized[k_position_axis_count];
		real3_dequantize_in_bounds(world->bounds, bits, dequantized, quantized);
		if (world_leaf(dequantized) == NONE && world_leaf(position) != NONE)
		{
			for (long step = 0;
				step < sizeof(g_simulation_position_nudge_table) / sizeof(g_simulation_position_nudge_table[0]); step++)
			{
				long candidate[k_position_axis_count];
				if (quantized_step(candidate, quantized, g_simulation_position_nudge_table[step], bits))
				{
					real3_dequantize_in_bounds(world->bounds, bits, dequantized, candidate);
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
	for (long i = 0; i < k_position_axis_count; i++)
		bitstream_write_number(stream, quantized[i], bits);
}

/* Reads a world position that simulation_write_position wrote with the same number of bits. */
// @retail 0x86e40
void simulation_read_position(s_bitstream *stream, real *position, long bits)
{
	s_structure_bsp_tag *world = g_loaded_level_section;
	long quantized[k_position_axis_count];
	for (long i = 0; i < k_position_axis_count; i++)
		quantized[i] = bitstream_read_number(stream, bits);
	real3_dequantize_in_bounds(world->bounds, bits, position, quantized);
}

/* Tells whether two world positions round to values at most one step apart on each axis.
   Compares them before any nudge that simulation_write_position might make to keep them inside the world. */
// @retail 0x86e90
byte simulation_positions_close(long bits, real const *first, real const *second)
{
	s_structure_bsp_tag *world = g_loaded_level_section;
	long quantized_a[k_position_axis_count];
	long quantized_b[k_position_axis_count];
	real3_quantize_in_bounds(first, world->bounds, bits, quantized_a);
	real3_quantize_in_bounds(second, world->bounds, bits, quantized_b);
	if (abs(quantized_a[0] - quantized_b[0]) > 1 ||
		abs(quantized_a[1] - quantized_b[1]) > 1 ||
		abs(quantized_a[2] - quantized_b[2]) > 1)
		return false;
	return true;
}

/* Writes coordinates in a reference frame that the reader knows. Each axis is limited to -10 to 10.
   A weapon shot can send the projectile's position after its first move relative to the first node it hits.
   The projectile can bounce before the sender takes that position.
   The receiver uses the node's current pose to recover the point in world coordinates. */
// @retail 0x86f10
void simulation_write_relative_position(s_bitstream *stream, long bits, real const *position)
{
	long quantized[k_position_axis_count];
	real3_quantize_in_bounds(position, g_simulation_relative_position_bounds_table, bits, quantized);
	for (long i = 0; i < k_position_axis_count; i++)
		bitstream_write_number(stream, quantized[i], bits);
}

/* Reads a relative position that simulation_write_relative_position wrote with the same number of bits. */
// @retail 0x86f50
void simulation_read_relative_position(s_bitstream *stream, long bits, real *position)
{
	long quantized[k_position_axis_count];
	for (long i = 0; i < k_position_axis_count; i++)
		quantized[i] = bitstream_read_number(stream, bits);
	real3_dequantize_in_bounds(g_simulation_relative_position_bounds_table, bits, position, quantized);
}

// Writes the game's machine mask followed by the addresses of the machines it selects.
// @retail 0x87c00
void simulation_write_machines(s_bitstream *stream, s_simulation_machine_list const *machines)
{
	stream_write_checked(stream, machines->mask, k_machine_mask_bits);
	for (long i = 0; i < k_machine_mask_bits; i++)
	{
		if (machines->mask & (1 << i))
			bitstream_write_buffer(stream, machines->addresses[i], k_machine_address_bits);
	}
}

/* Reads the machine list and returns true if the stream has no error or overflow.
   Each address goes in the slot selected by its mask bit. Clears the addresses of absent machines.
   Returns false if the stream runs out. */
// @retail 0x87c80
bool simulation_read_machines(s_bitstream *stream, s_simulation_machine_list *machines)
{
	machines->mask = bitstream_read_number(stream, k_machine_mask_bits);
	for (long i = 0; i < k_machine_mask_bits; i++)
	{
		if (machines->mask & (1 << i))
			bitstream_read_buffer(stream, machines->addresses[i], k_machine_address_bits);
		else
			memset(machines->addresses[i], 0, sizeof(machines->addresses[i]));
	}
	if (!stream_overflowed(stream))
		return true;
	return false;
}
