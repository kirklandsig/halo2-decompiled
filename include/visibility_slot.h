/* For each player the renderer counts the visible pixels of lens flares and water. Each slot holds
   the data to draw the test again while earlier results are still pending. */

#ifndef VISIBILITY_SLOT_H
#define VISIBILITY_SLOT_H

#include "base_definitions.h"

/* What a visibility test is for */
enum e_visibility_slot_kind
{
	_visibility_slot_object_flare = 0,
	_visibility_slot_effect_flare = 1,
	_visibility_slot_light_flare = 2,
	_visibility_slot_sky_flare = 3,
	_visibility_slot_second_flare_test = 4,  /* a smaller test whose result multiplies the flare's visibility */
	_visibility_slot_water = 5,

	/* masks for visibility_slots_draw */
	k_visibility_slots_flares = 0xf,
	k_visibility_slots_flare_tests = 0x1f,
	k_visibility_slots_water = 1 << _visibility_slot_water,
};

enum
{
	k_visibility_slot_count = 511,
	k_no_visibility_slot = k_visibility_slot_count,
	k_visibility_test_frame_count = 3,
	k_visibility_slot_data_size = 24,
	k_visibility_slot_word_shift = 5,
	k_visibility_slot_bit_mask = 0x1f,
};

/* These five fields identify the same test across frames. */
struct s_slot_key
{
	byte for_first_person;
	union
	{
		long player_index;
		real amount; /* water_test_visibility reuses the place for the visible fraction */
	};
	long kind;
	long owner_index;
	long flare_index;
};

/* The first five fields identify a test in the renderer's slot array. */
struct s_visibility_slot
{
	dword for_first_person : 1;
	dword player_index : 2;
	dword kind : 3;  /* e_visibility_slot_kind */
	dword owner_index : 12;  /* object, effect or light index, zero for sky and water */
	dword flare_index : 6;  /* place of the flare within its owner */
	dword visible_fraction : 8;  /* 0 to 255, smoothed for flares */
	dword used : 1;  /* assigned to an owner */
	dword valid : 1;  /* requested this frame */
	dword size : 5;  /* bytes in data */
	dword linked_slot_index : 9;  /* second test for this flare, or k_no_visibility_slot */
	dword total_pixels : 16;  /* area of the test before occlusion, capped at 65535 */
	byte data[k_visibility_slot_data_size];  /* flare record or pointer to the water plane */
};

/* The renderer shares the slots among players. count is one past the highest slot allocated so far.
   Releasing a slot leaves count unchanged.
   Three bitsets take turns marking the slots tested each frame. The renderer checks for results
   two frames later. A slot's bits stay set until the slot is released. */
struct s_visibility_storage
{
	s_visibility_slot slots[k_visibility_slot_count];
	long count;
	dword bitsets[k_visibility_test_frame_count][(k_visibility_slot_count + 31) / 32];
};

#endif
