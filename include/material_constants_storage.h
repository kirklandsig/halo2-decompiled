/* The water renderer uses the same transform to place the mesh corners in the world
   and to position the vertices when it draws the water. */

#ifndef MATERIAL_CONSTANTS_STORAGE_H
#define MATERIAL_CONSTANTS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

struct s_material_constants_storage
{
    real matrix[3][4];
};

extern s_material_constants_storage g_material_constants_storage;
CHECK_OFFSET(s_material_constants_storage, matrix, 0x0);

CHECK_SIZE(s_material_constants_storage, 0x30);

#endif
