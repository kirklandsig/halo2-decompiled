/* The water renderer uses the same transform to place the mesh corners in the world
   and to position the vertices when it draws the water. */

#ifndef MATERIAL_CONSTANTS_STORAGE_H
#define MATERIAL_CONSTANTS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

enum
{
	k_water_transform_rows = 3,
	k_water_transform_columns = 4
};

/* The render queue uses one row per world coordinate. The last column holds the translation. */
struct s_material_constants_storage
{
	real matrix[k_water_transform_rows][k_water_transform_columns];
};

CHECK_OFFSET(s_material_constants_storage, matrix, 0x0);
CHECK_SIZE(s_material_constants_storage, 0x30);

extern s_material_constants_storage g_material_constants_storage;

#endif
