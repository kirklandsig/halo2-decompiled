/* A MOPP stores a collision tree as a sequence of commands. Closest-point queries and linear casts search
   it as the second body. A linear cast sweeps the moving shape's bounding box through the tree's grid. */

#ifndef PHYSLIB_MOPP_CAST_H
#define PHYSLIB_MOPP_CAST_H

struct s_physlib_child_query_body;
struct s_physlib_distance_query_input;

/* Find the closest points against the first body's MOPP by reversing the query.
   Move each point to the other body along the normal, reverse the normal and report the bodies
   in the caller's order. point_collector is the address of the c_physlib_collision_point_collector
   that receives the points. */
void __cdecl physlib_mopp_query_closest_points_swapped(
	s_physlib_child_query_body const *mopp_body, s_physlib_child_query_body const *other_body,
	s_physlib_distance_query_input const *input, long point_collector);

/* Finds where the first body meets the second body's tree along the cast path.
   Reads the path and tolerance from input as an s_physlib_mopp_cast_input in physlib_mopp_cast.cpp.
   The cast computes the box in the tree body's frame and rotates the input displacement into that frame.
   The grid walker converts both to cell units.
   The tolerance expands the shape bounds and is added again to the half extents.
   The main collector receives sweep hits and the optional start collector receives initial contacts. */
void __cdecl physlib_mopp_query_linear_cast(
	void const *swept_body, void const *mopp_body, void const *input, void *collector, void *start_collector);

#endif
