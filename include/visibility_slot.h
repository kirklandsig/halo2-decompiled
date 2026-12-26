/* The slots of the visibility tests (g_visibility_test_storage.visibility). Each slot stands for a lens flare or
   the water of one view, whose visible pixels the graphics device counts
   (src/render_filters_and_visibility.cpp). */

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
	_visibility_slot_second_flare_test = 4,
	_visibility_slot_water = 5,

	/* masks for visibility_slots_draw */
	k_visibility_slots_flares = 0xf,
	k_visibility_slots_flare_tests = 0x1f,
	k_visibility_slots_water = 1 << _visibility_slot_water,
};

/* The first five fields identify the test, kind is an e_visibility_slot_kind. A linked test multiplies the visible fraction unless
   linked_slot_index is k_no_visibility_slot. A used slot has an owner and a valid slot holds this frame's draw data. */
struct s_visibility_slot
{
	dword for_first_person : 1;
	dword player_index : 2;
	dword kind : 3;
	dword owner_index : 12;
	dword flare_index : 6;
	dword visible_fraction : 8;
	dword used : 1;
	dword valid : 1;
	dword size : 5;
	dword linked_slot_index : 9;
	dword total_pixels : 16;
	byte data[24];
};

enum
{
	k_visibility_slot_count = 511,
	k_no_visibility_slot = 0x1ff,
	k_visibility_test_frame_count = 3,
};

/* count is one past the highest slot allocated so far. Releasing a slot leaves count unchanged.
   Three bitsets take turns marking the slots tested each frame. Results are read two frames later. */
struct s_visibility_storage
{
	s_visibility_slot slots[k_visibility_slot_count];
	long count;
	dword bitsets[k_visibility_test_frame_count][16];
};


#include "visibility_test_storage.h"
#endif
