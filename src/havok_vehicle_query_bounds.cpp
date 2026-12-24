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
 hkVector4 field_0;
 hkVector4 field_10;
 hkVector4 field_20;
 hkTransform field_30;
 __m128 field_70[2];
};

// Transforms a local box to world bounds and applies them to the component query volume if present.
// @retail 0x1cfb90
void havok_component_update_query_bounds(s_havok_component *component, transform4x3f const *transform, void const *limits)
{
	if (component->unknown9c)
	{
		real_bounds const *bounds = (real_bounds const *)limits;
		s_havok_query_box_transform box;
		box.field_20(0) = (*(real const volatile *)&bounds[0].lo + bounds[0].hi) * 0.5f;
		box.field_20(1) = (bounds[1].lo + bounds[1].hi) * 0.5f;
		box.field_20(2) = (*(real const volatile *)&bounds[2].hi + bounds[2].lo) * 0.5f;
		box.field_20(3) = 0.0f;
		box.field_0.set(
			(bounds[0].hi - bounds[0].lo) * 0.5f,
			(bounds[1].hi - bounds[1].lo) * 0.5f,
			(bounds[2].hi - bounds[2].lo) * 0.5f);
		box.field_30.m_rotation.m_col0.set(transform->forward.i, transform->forward.j, transform->forward.k);
		box.field_30.m_rotation.m_col1.set(transform->left.i, transform->left.j, transform->left.k);
		box.field_30.m_rotation.m_col2.set(transform->up.i, transform->up.j, transform->up.k);
		box.field_10.set(transform->position.x, transform->position.y, transform->position.z);
		box.field_30.m_translation = box.field_10;
		havok_box_compute_bounds((__m128 const *)&box.field_30, &box.field_0.m_quad, &box.field_20.m_quad, 0.0f, box.field_70);
		((c_havok_query_bounds_volume *)component->unknown9c)->havok_bounds_volume_set_corners(box.field_70);
	}
}
