// The view stack has room for two frames of camera, projection and effect data for later use.

#ifndef SAVED_FRAMES_STORAGE_H
#define SAVED_FRAMES_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"

struct s_saved_frame_view
{
    short index, mode;
    word unknown04;
    byte flag06;
    bool scaled;
    short location;
    byte unknown0a[2];
    point3f position;
    byte view[0x74];
    byte projection[0xc0];
    byte records[0x120];
    byte view_effects[0x2c];
};

struct s_saved_frames_storage
{
    s_saved_frame_view frames[2];
};

extern s_saved_frames_storage g_saved_frames_storage;
typedef char assert_saved_frames_offset_0[(offsetof(s_saved_frames_storage, frames) == 0x0) ? 1 : -1];

typedef char assert_saved_frames_size[(sizeof(s_saved_frames_storage) == 0x530) ? 1 : -1];

#endif
