/* Vehicle contact queries use bounds aligned with the world axes. */

#ifndef HAVOK_VEHICLE_QUERY_BOUNDS_H
#define HAVOK_VEHICLE_QUERY_BOUNDS_H

struct s_havok_component;
struct transform4x3f;

/* The limits give the low and high coordinates along each local axis in x, y, z order. Setting the query
   volume's bounds also refreshes its overlaps if the volume belongs to a world. */
void __fastcall havok_component_update_query_bounds(
	s_havok_component *component, transform4x3f const *transform, void const *limits);

#endif
