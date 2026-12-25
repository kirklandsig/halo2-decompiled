/* The renderer applies a unit's animation overlays to this copy of its node transforms.
   The overlays leave the unit's stored pose unchanged. */

#ifndef MATRICES_STORAGE_H
#define MATRICES_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

struct s_matrices_storage
{
    transform4x3f matrices[255];
};

extern s_matrices_storage g_matrices_storage;
CHECK_OFFSET(s_matrices_storage, matrices, 0x0);

CHECK_SIZE(s_matrices_storage, 0x33cc);

#endif
