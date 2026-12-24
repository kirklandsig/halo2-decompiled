#ifndef PARTICLE_DIRECTION_CELLS_H
#define PARTICLE_DIRECTION_CELLS_H
// The state of the wind in a level: one cell for each wind source of the level, whose direction and strength
// wander a little with each update, and the noise that is added when the wind is sampled at a position.

#include "base_definitions.h"
#include "real_math_types.h"
#include <stddef.h>

/* One wind source. strength_fraction goes from 0 to 1 and the two variations from -1 to 1; each takes a
   small random step at each update. interpolation is the strength between the minimum and maximum of the
   source's tag. The direction vector includes both this strength and the source's scale. */
struct s_cell
{
	byte active;
	byte unknown01[3];
	real strength_fraction;
	real yaw_variation;
	real pitch_variation;
	real interpolation;
	vector3f direction;
};

/* The noise table holds three bands of eight rows with eight samples each. tick counts the updates and moves
   the place in the table that is read. */
struct s_cell_field_globals
{
	vector3f noise[24][8];
	short cell_count;
	s_cell cells[32];
	long tick;
};

typedef char check_cell_field_globals_size[sizeof(s_cell_field_globals) == 0xd08 ? 1 : -1];

/* particle_direction_cells_initialize_for_new_map clears all of it at once. */
struct s_particle_direction_cell_state
{
	bool initialized;
	s_cell_field_globals cell_field;
};

typedef char assert_cell_count_offset[(offsetof(s_cell_field_globals, cell_count) == 0x900) ? 1 : -1];
typedef char assert_cells_offset[(offsetof(s_cell_field_globals, cells) == 0x904) ? 1 : -1];
typedef char assert_cell_tick_offset[(offsetof(s_cell_field_globals, tick) == 0xd04) ? 1 : -1];
typedef char assert_cell_field_offset[(offsetof(s_particle_direction_cell_state, cell_field) == 4) ? 1 : -1];
typedef char assert_cell_state_size[(sizeof(s_particle_direction_cell_state) == 0xd0c) ? 1 : -1];

extern s_particle_direction_cell_state g_particle_direction_cells;

#endif
