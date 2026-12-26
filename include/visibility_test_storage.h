/* The renderer checks each player's flare and water tests at most once per frame,
   two frames after drawing them. */

#ifndef VISIBILITY_TEST_STORAGE_H
#define VISIBILITY_TEST_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "globals.h"
#include "visibility_slot.h"

/* Frame and view selection shared by all visibility tests. */
struct s_visibility_test_storage
{
	byte active;  /* tests enabled for this frame */
	byte can_read_visibility;  /* false in the unused frame modes 4 through 7 of e_frame_mode (timed_effect.h) */
	byte unknown_2[0x2];
	s_visibility_storage visibility;
	long frame;  /* last frame that enabled tests */
	long frames[k_local_player_limit];  /* last frame each view read results */
	long view_index;  /* NONE outside a selected view */
};
CHECK_OFFSET(s_visibility_test_storage, active, 0x0);
CHECK_OFFSET(s_visibility_test_storage, can_read_visibility, 0x1);
CHECK_OFFSET(s_visibility_test_storage, visibility, 0x4);
CHECK_OFFSET(s_visibility_test_storage, frame, 0x40a8);
CHECK_OFFSET(s_visibility_test_storage, frames, 0x40ac);
CHECK_OFFSET(s_visibility_test_storage, view_index, 0x40bc);
CHECK_SIZE(s_visibility_test_storage, 0x40c0);

extern s_visibility_test_storage g_visibility_test_storage;

#endif
