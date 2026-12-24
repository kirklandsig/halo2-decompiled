#include "base_definitions.h"
#include "havok_components.h"
// @flags /O2 /arch:SSE /Gr

class c_havok_query_bounds_volume
{
public:
 void havok_bounds_volume_set_corners(__m128 const *arg_0);
};
void __cdecl havok_box_compute_bounds(__m128 const *arg_0, __m128 const *arg_1,
 __m128 const *arg_2, real arg_3, __m128 *arg_4);

struct s_havok_query_box_transform
{
 hkVector4 half_extents;
 hkVector4 position;
 hkVector4 local_center;
 hkTransform local_to_world;
 __m128 world_bounds[2];
};

// Transforms a local box to world bounds and applies them to the component query volume if present.
// @retail 0x1cfb90
void havok_component_update_query_bounds(s_havok_component *component, transform4x3f const *transform, void const *limits)
{
	if (component->query_bounds_volume)
	{
		real_bounds const *bounds = (real_bounds const *)limits;
		s_havok_query_box_transform box;
		box.local_center(0) = (*(real const volatile *)&bounds[0].lo + bounds[0].hi) * 0.5f;
		box.local_center(1) = (bounds[1].lo + bounds[1].hi) * 0.5f;
		box.local_center(2) = (*(real const volatile *)&bounds[2].hi + bounds[2].lo) * 0.5f;
		box.local_center(3) = 0.0f;
		box.half_extents.set(
			(bounds[0].hi - bounds[0].lo) * 0.5f,
			(bounds[1].hi - bounds[1].lo) * 0.5f,
			(bounds[2].hi - bounds[2].lo) * 0.5f);
		box.local_to_world.m_rotation.m_col0.set(transform->forward.i, transform->forward.j, transform->forward.k);
		box.local_to_world.m_rotation.m_col1.set(transform->left.i, transform->left.j, transform->left.k);
		box.local_to_world.m_rotation.m_col2.set(transform->up.i, transform->up.j, transform->up.k);
		box.position.set(transform->position.x, transform->position.y, transform->position.z);
		box.local_to_world.m_translation = box.position;
		havok_box_compute_bounds((__m128 const *)&box.local_to_world, &box.half_extents.m_quad, &box.local_center.m_quad, 0.0f, box.world_bounds);
		((c_havok_query_bounds_volume *)component->query_bounds_volume)->havok_bounds_volume_set_corners(box.world_bounds);
	}
}
