/* The water renderer uses the same transform to place the mesh corners in the world
   and to position the vertices when it draws the water. */

#ifndef MATERIAL_CONSTANTS_STORAGE_H
#define MATERIAL_CONSTANTS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_material_constants_storage
{
    real matrix[3][4];
};

extern s_material_constants_storage g_material_constants_storage;
typedef char assert_material_constants_offset_0[(offsetof(s_material_constants_storage, matrix) == 0x0) ? 1 : -1];

typedef char assert_material_constants_size[(sizeof(s_material_constants_storage) == 0x30) ? 1 : -1];

#endif
