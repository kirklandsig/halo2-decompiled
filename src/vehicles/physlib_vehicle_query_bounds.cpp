// @flags /O2 /arch:SSE /Gr
// Vehicle contact queries use bounds aligned with the world axes. These bounds enclose the vehicle's
// local query box after rotation and translation. The transform's scale is ignored.
#include "base_definitions.h"
#include "physlib_components.h"
#include "physlib_vehicle_query_bounds.h"
#include "physlib_box_bounds.h"
#include "vehicle_tag_definition.h"

// This view of c_physlib_query_bounds_volume omits the base's virtual methods to match the original's code.
#define c_physlib_query_bounds_volume_view c_physlib_query_bounds_volume
class c_physlib_query_bounds_volume_view
{
public:
	void physlib_bounds_volume_set_corners(__m128 const *replacement_bounds);
};
#undef c_physlib_query_bounds_volume_view

struct s_physlib_query_box_transform
{
	s_physlib_vector4 half_extents;
	s_physlib_vector4 position;
	s_physlib_vector4 local_center;
	s_physlib_pose local_to_world;
	__m128 world_bounds[2];
};

// Updates the vehicle's query volume to enclose its transformed local box.
// The limits give the low and high coordinates along each local axis in x, y, z order.
// Setting the query volume's bounds also refreshes its overlaps if the volume belongs to a world.
// @retail 0x1cfb90
void physlib_component_update_query_bounds(s_physlib_component *component, transform4x3f const *transform, void const *limits)
{
	if (component->query_bounds_volume_address)
	{
		s_vehicle_query_bounds const *bounds = (s_vehicle_query_bounds const *)limits;
		s_physlib_query_box_transform box;
		// The volatile reads and the order of the sums match the original's code.
		box.local_center(0) = (*(real const volatile *)&bounds->x.lo + bounds->x.hi) * 0.5f;
		box.local_center(1) = (bounds->y.lo + bounds->y.hi) * 0.5f;
		box.local_center(2) = (*(real const volatile *)&bounds->z.hi + bounds->z.lo) * 0.5f;
		box.local_center(3) = 0.0f;
		box.half_extents.set(
			(bounds->x.hi - bounds->x.lo) * 0.5f,
			(bounds->y.hi - bounds->y.lo) * 0.5f,
			(bounds->z.hi - bounds->z.lo) * 0.5f);

		box.local_to_world.m_rotation.m_col0.set(transform->forward.i, transform->forward.j, transform->forward.k);
		box.local_to_world.m_rotation.m_col1.set(transform->left.i, transform->left.j, transform->left.k);
		box.local_to_world.m_rotation.m_col2.set(transform->up.i, transform->up.j, transform->up.k);
		box.position.set(transform->position.x, transform->position.y, transform->position.z);
		box.local_to_world.m_translation = box.position;

		// physlib_box_compute_bounds reads the transform as three rotation columns followed by the translation.
		physlib_box_compute_bounds((__m128 const *)&box.local_to_world, &box.half_extents.m_quad,
			&box.local_center.m_quad, 0.0f, box.world_bounds);
		((c_physlib_query_bounds_volume *)component->query_bounds_volume_address)->physlib_bounds_volume_set_corners(box.world_bounds);
	}
}
