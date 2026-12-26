/* Body assembly and sweeps copy the placement of c_child_transform (child_transform.h) as an hkTransform. */

#ifndef CHILD_TRANSFORM_PLACEMENT_H
#define CHILD_TRANSFORM_PLACEMENT_H

#include "havok_components.h"
#include "havok_reference.h"
#include "child_transform_sizes.h"
#include "layout_checks.h"

struct c_child_transform : c_havok_reference_counted
{
	dword user_value;
	c_havok_reference_counted *child;
	hkTransform transform;
	c_child_transform(c_havok_reference_counted *child_shape);
};
CHECK_OFFSET(c_child_transform, child, 0xc);
CHECK_SIZE(c_child_transform, k_child_transform_block_size);

#endif
