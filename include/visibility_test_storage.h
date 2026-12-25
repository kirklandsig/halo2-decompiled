#ifndef VISIBILITY_TEST_STORAGE_H
#define VISIBILITY_TEST_STORAGE_H

/* Visibility tests count the visible pixels of a lens flare or water plane. */

#include "layout_checks.h"
#include "base_definitions.h"
#include "visibility_slot.h"

/* active enables tests for the current frame. Modes 4 through 7 disable reads via can_read_visibility.
   frame records the last frame that enabled tests. Each entry in frames records when that player last
   read results from two frames earlier. player_index selects the player's slots or is NONE. */
struct s_visibility_test_storage
{
    byte active;
    byte can_read_visibility;
    byte unknown_2[0x2];
    s_visibility_storage visibility;
    long frame;
    long frames[4];
    long player_index;
};

extern s_visibility_test_storage g_visibility_test_storage;
CHECK_OFFSET(s_visibility_test_storage, active, 0x0);
CHECK_OFFSET(s_visibility_test_storage, can_read_visibility, 0x1);
CHECK_OFFSET(s_visibility_test_storage, visibility, 0x4);
CHECK_OFFSET(s_visibility_test_storage, frame, 0x40a8);
CHECK_OFFSET(s_visibility_test_storage, frames, 0x40ac);
CHECK_OFFSET(s_visibility_test_storage, player_index, 0x40bc);

CHECK_SIZE(s_visibility_test_storage, 0x40c0);

#endif
