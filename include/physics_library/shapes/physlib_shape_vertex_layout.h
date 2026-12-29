/* Collision queries ask a convex shape for its vertices. The layout tells how many there are, how far
   apart they lie and who supplies the storage. The fourth component of a vertex can carry its ID. */

#ifndef PHYSLIB_SHAPE_VERTEX_LAYOUT_H
#define PHYSLIB_SHAPE_VERTEX_LAYOUT_H

/* Float bits for 0.5, keeping the fourth lane a normal float while its low 16 bits hold the vertex ID. */
#define k_physlib_vertex_id_float_tag 0x3f000000

/* A shape describes the array of vertices it supplies to a query. */
struct s_physlib_shape_vertex_layout
{
	long count;
	/* Set for boxes, spheres and triangles, which write their vertices into a buffer of the caller.
	   Clear for capsules and sphere sets, which already hold them as an array of vectors. */
	bool uses_caller_storage;
	long stride; /* bytes per vertex */

	s_physlib_shape_vertex_layout(long count_, long stride_, bool uses_caller_storage_)
	{
		count = count_;
		stride = stride_;
		uses_caller_storage = uses_caller_storage_;
	}
};

#endif
