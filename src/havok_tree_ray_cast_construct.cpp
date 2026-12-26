// @flags /O2 /GL-
// The constructor clears the leaf filter. The cast copies the filter from the incoming ray when it starts.
// The search visits nearer cells first and either keeps the closest hit or reports hits to a callback.

#include "havok_tree_shape.h"

// @retail 0x2df670
c_havok_tree_ray_cast::c_havok_tree_ray_cast()
{
	ray.ray_filter = 0;
}
