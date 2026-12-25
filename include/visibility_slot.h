/* The slots of the visibility tests (g_visibility_test_storage.visibility). Each slot stands for a lens flare or
   the water of one view, whose visible pixels the graphics device counts
   (src/render_filters_and_visibility.cpp). */

#ifndef VISIBILITY_SLOT_H
#define VISIBILITY_SLOT_H

#include "base_definitions.h"

/* The first five fields identify the test. Kinds 0 to 3 are object, effect, light and sky flares,
   4 is a second flare test and 5 is water. A linked test multiplies the visible fraction unless
   linked_slot_index is 0x1ff. A used slot has an owner and a valid slot holds this frame's draw data. */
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

/* count is one past the highest slot allocated so far. Releasing a slot leaves count unchanged.
   Three bitsets take turns marking the slots tested each frame. Results are read two frames later. */
struct s_visibility_storage
{
	s_visibility_slot slots[511];
	long count;
	dword bitsets[3][16];
};


#include "visibility_test_storage.h"
#endif
