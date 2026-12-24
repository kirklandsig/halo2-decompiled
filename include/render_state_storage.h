#ifndef RENDER_STATE_STORAGE_H
#define RENDER_STATE_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "visibility_slot.h"

struct s_render_state_storage
{
    byte active;
    byte can_read_visibility;
    byte unknown_2[0x2];
    s_visibility_storage visibility;
    long frame;
    long frames[4];
    long player_index;
};

extern s_render_state_storage g_render_state_storage;
typedef char assert_render_state_offset_0[(offsetof(s_render_state_storage, active) == 0x0) ? 1 : -1];
typedef char assert_render_state_offset_1[(offsetof(s_render_state_storage, can_read_visibility) == 0x1) ? 1 : -1];
typedef char assert_render_state_offset_4[(offsetof(s_render_state_storage, visibility) == 0x4) ? 1 : -1];
typedef char assert_render_state_offset_40a8[(offsetof(s_render_state_storage, frame) == 0x40a8) ? 1 : -1];
typedef char assert_render_state_offset_40ac[(offsetof(s_render_state_storage, frames) == 0x40ac) ? 1 : -1];
typedef char assert_render_state_offset_40bc[(offsetof(s_render_state_storage, player_index) == 0x40bc) ? 1 : -1];

typedef char assert_render_state_size[(sizeof(s_render_state_storage) == 0x40c0) ? 1 : -1];

#endif
