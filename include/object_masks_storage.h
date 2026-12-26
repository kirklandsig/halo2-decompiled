/* A search can reach an object through several clusters. Its stamp makes each object count only once. */

#ifndef OBJECT_MASKS_STORAGE_H
#define OBJECT_MASKS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "object_lifecycle.h"

/* Object searches share this table. The low half of the object index selects the mark. */
struct s_object_masks_storage
{
	bool active;  /* set for the duration of a search */
	byte unknown_1[0x3];
	long stamp;  /* incremented when a search begins */
	long marks[k_object_capacity];  /* a match with stamp means already visited */
};
CHECK_OFFSET(s_object_masks_storage, active, 0x0);
CHECK_OFFSET(s_object_masks_storage, stamp, 0x4);
CHECK_OFFSET(s_object_masks_storage, marks, 0x8);
CHECK_SIZE(s_object_masks_storage, 0x2008);

extern s_object_masks_storage g_object_masks_storage;

#endif
