// @flags /O2 /GL-
// A tree ray cast starts with no leaf filter and copies the filter from the incoming ray.
// The search visits nearer cells first and either keeps the closest hit or reports hits to a callback.

#include "havok_tree_shape.h"

// @retail 0x2df670
c_havok_tree_ray_cast::c_havok_tree_ray_cast()
{
	ray.ray_filter = 0;
}
