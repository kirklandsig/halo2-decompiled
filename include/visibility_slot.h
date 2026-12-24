/* The slots of the visibility tests (g_render_state_storage.visibility). Each slot stands for a lens flare or
   the water of one view, whose visible pixels the graphics device counts
   (src/render_filters_and_visibility.cpp). */

#ifndef VISIBILITY_SLOT_H
#define VISIBILITY_SLOT_H

#include "base_definitions.h"

/* A slot of 32 bytes. The first five fields are its key: a is set for a flare in the first person view, b is
   the index of the player, c the kind (0 to 3 the flares of objects, effects, lights and the sky, 4 the
   second test of a flare, 5 the water), d the index of the owner and e the number of the flare on it. f is
   the visible fraction, 0 to 255. used is set while the slot has an owner, and valid once it was asked for in
   this frame and holds data, of size bytes, for the callback that draws its shape. j is the index of a linked
   slot whose fraction multiplies this one's, or 0x1ff for none, and k the number of pixels of the whole
   shape. */
struct s_slot
{
	dword a : 1;
	dword b : 2;
	dword c : 3;
	dword d : 12;
	dword e : 6;
	dword f : 8;
	dword used : 1;
	dword valid : 1;
	dword size : 5;
	dword j : 9;
	dword k : 16;
	byte data[24];
};

/* count is one past the highest slot allocated so far. Releasing a slot leaves count unchanged.
   Three bitsets take turns marking the slots tested each frame. Results are read two frames later. */
struct s_visibility_storage
{
	s_slot slots[511];
	long count;
	dword bitsets[3][16];
};


#include "render_state_storage.h"
#endif
