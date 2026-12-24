#ifndef PARTICLE_DIRECTION_CELLS_H
#define PARTICLE_DIRECTION_CELLS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include <stddef.h>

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

/* the cells' noise table, the cells themselves and the tick that drives the
   noise, held together */
struct s_cell_field_globals
{
	vector3f noise[24][8];
	short cell_count;
	s_cell cells[32];
	long tick;
};

typedef char check_cell_field_globals_size[sizeof(s_cell_field_globals) == 0xd08 ? 1 : -1];

/* The clear at 0x11be2d covers the flag and the entire field at 0x4f93bc. */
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
