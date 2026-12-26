/* The vehicle query volume encloses the rotated and translated local box in world axes. */

#ifndef HAVOK_VEHICLE_QUERY_BOUNDS_H
#define HAVOK_VEHICLE_QUERY_BOUNDS_H

struct s_havok_component;
struct transform4x3f;

/* Does nothing without a query volume. limits points to the vehicle's local s_vehicle_query_bounds,
   three real_bounds pairs in x, y, z order.
   Ignores transform scale and refreshes overlaps if the volume belongs to a world. */
void __fastcall havok_component_update_query_bounds(
	s_havok_component *component, transform4x3f const *transform, void const *limits);

#endif
