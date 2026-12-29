// @flags /O2 /GL-
// The constructor clears the leaf filter for one ray's search through a tree.
// The cast copies the filter from the incoming ray when it starts and visits nearer cells first.
// It either reports hits to a callback or keeps the last hit reported. The last hit is guaranteed
// to be the closest only if each child rejects hits beyond the current limit.

#include "physlib_tree_shape.h"

// @retail 0x2df670
c_physlib_tree_ray_cast::c_physlib_tree_ray_cast()
{
	ray.ray_filter = 0;
}
