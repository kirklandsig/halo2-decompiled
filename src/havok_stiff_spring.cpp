// A stiff spring description starts with the distance between its anchors as the default rest length.
#include "base_definitions.h"
#include "havok_components.h"
// @flags /O2 /arch:SSE /Gr

struct c_transformed_point
{
 __m128 value;
 void transform(const void *matrix, const __m128 *point);
};

// This view of s_havok_spring_description uses the rigid bodies to transform the pivots.
struct s_havok_spring_anchors
{
 hkRigidBody *body_a;
 hkRigidBody *body_b;
 __m128 pivot_a;
 __m128 pivot_b;
 real rest_length;
 void havok_spring_anchors_initialize(hkRigidBody *first_body, hkRigidBody *second_body, const __m128 *first_pivot, const __m128 *second_pivot);
};

// Store the pivots in body coordinates and measure their initial distance in world space.
// The component joint builder replaces that distance with the physics model's rest length.
// @retail 0x1ce8d0
void s_havok_spring_anchors::havok_spring_anchors_initialize(hkRigidBody *first_body, hkRigidBody *second_body, const __m128 *first_pivot, const __m128 *second_pivot)
{
 // Written this way to match the original's code.
 hkRigidBody *const *second_body_slot = &second_body;
 body_a = first_body;
 body_b = *second_body_slot;
 pivot_a = *first_pivot;
 pivot_b = *second_pivot;

 c_transformed_point world_a, world_b;
 world_a.transform(&first_body->m_motion->m_transform, first_pivot);
 world_b.transform(&(*second_body_slot)->m_motion->m_transform, second_pivot);
 __m128 delta = _mm_sub_ps(world_a.value, world_b.value);
 delta = _mm_mul_ps(delta, delta);
 __m128 xy_squared = _mm_add_ss(_mm_shuffle_ps(delta, delta, 0x55), delta);
 delta = _mm_add_ss(_mm_shuffle_ps(delta, delta, 0xaa), xy_squared);
 delta = _mm_sqrt_ss(delta);
 real distance;
 _mm_store_ss(&distance, delta);
 rest_length = distance;
}
