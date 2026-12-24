/* A shared buffer for the pose of one object, a rotation, a position and a scale for each of up to 255 nodes.
   object_transforms.cpp works in it when the object keeps no pose of its own or its own must not change. */

#ifndef ORIENTATIONS_STORAGE_H
#define ORIENTATIONS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"

struct rigid_transform_scaled
{
    quaternionf rotation;
    point3f position;
    real scale;
};

struct s_orientations_storage
{
    rigid_transform_scaled orientations[255];
};

extern __declspec(align(16)) s_orientations_storage g_orientations_storage;
typedef char assert_orientations_offset_0[(offsetof(s_orientations_storage, orientations) == 0x0) ? 1 : -1];

typedef char assert_orientations_size[(sizeof(s_orientations_storage) == 0x1fe0) ? 1 : -1];

#endif
