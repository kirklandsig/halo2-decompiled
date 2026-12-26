#ifndef HAVOK_SHAPE_VERTEX_LAYOUT_H
#define HAVOK_SHAPE_VERTEX_LAYOUT_H

/* A shape describes the array of vertices it supplies to a query. */
struct s_havok_shape_vertex_layout
{
	long count;
	bool uses_caller_storage; /* Set for boxes, spheres and triangles, clear for capsules and sphere sets. */
	long stride; /* bytes per vertex */

	s_havok_shape_vertex_layout(long count_, long stride_, bool valid_)
	{
		count = count_;
		stride = stride_;
		uses_caller_storage = valid_;
	}
};

#endif
