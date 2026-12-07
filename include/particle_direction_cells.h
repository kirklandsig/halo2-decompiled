#ifndef PARTICLE_DIRECTION_CELLS_H
#define PARTICLE_DIRECTION_CELLS_H

#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include <stddef.h>

struct s_cell
{
	byte active;
	byte unknown01[3];
	real value4;
	real value8;
	real valuec;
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
struct s_state_11be20
{
	bool initialized;
	s_cell_field_globals cell_field;
};

typedef char assert_cell_count_offset[(offsetof(s_cell_field_globals, cell_count) == 0x900) ? 1 : -1];
typedef char assert_cells_offset[(offsetof(s_cell_field_globals, cells) == 0x904) ? 1 : -1];
typedef char assert_cell_tick_offset[(offsetof(s_cell_field_globals, tick) == 0xd04) ? 1 : -1];
typedef char assert_cell_field_offset[(offsetof(s_state_11be20, cell_field) == 4) ? 1 : -1];
typedef char assert_cell_state_size[(sizeof(s_state_11be20) == 0xd0c) ? 1 : -1];

extern s_state_11be20 g_4f93b8;

#endif
