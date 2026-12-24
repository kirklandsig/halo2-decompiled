/* The renderer applies a unit's animation overlays to this copy of its node transforms.
   The overlays leave the unit's stored pose unchanged. */

#ifndef MATRICES_STORAGE_H
#define MATRICES_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"

struct s_matrices_storage
{
    transform4x3f matrices[255];
};

extern s_matrices_storage g_matrices_storage;
typedef char assert_matrices_offset_0[(offsetof(s_matrices_storage, matrices) == 0x0) ? 1 : -1];

typedef char assert_matrices_size[(sizeof(s_matrices_storage) == 0x33cc) ? 1 : -1];

#endif
