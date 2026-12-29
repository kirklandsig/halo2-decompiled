/* The vehicle query volume encloses the rotated and translated local box in world axes. */

#ifndef PHYSLIB_VEHICLE_QUERY_BOUNDS_H
#define PHYSLIB_VEHICLE_QUERY_BOUNDS_H

struct s_physlib_component;
struct transform4x3f;

/* Updates the query volume's world bounds from the vehicle's local box. Does nothing without a
   query volume. limits points to an s_vehicle_query_bounds with three real_bounds pairs in x, y, z
   order. The update ignores transform scale and refreshes overlaps if the volume belongs to a world. */
void __fastcall physlib_component_update_query_bounds(
	s_physlib_component *component, transform4x3f const *transform, void const *limits);

#endif
