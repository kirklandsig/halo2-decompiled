#include "base_definitions.h"
#include "havok_components.h"
// @flags /O2 /arch:SSE /Gr

struct c_transformed_point
{
 __m128 value;
 void transform(const void *matrix, const __m128 *point);
};

struct s_havok_spring_anchors
{
 hkRigidBody *body_a;
 hkRigidBody *body_b;
 __m128 pivot_a;
 __m128 pivot_b;
 real rest_length;
 void havok_spring_anchors_initialize(hkRigidBody *arg_1, hkRigidBody *arg_2, const __m128 *arg_3, const __m128 *arg_4);
};

// Stores both bodies and local pivots and sets the spring length to their initial distance in world space.
// @retail 0x1ce8d0
void s_havok_spring_anchors::havok_spring_anchors_initialize(hkRigidBody *arg_1, hkRigidBody *arg_2, const __m128 *arg_3, const __m128 *arg_4)
{
 hkRigidBody *const *local_5 = &arg_2;
 body_a = arg_1;
 body_b = *local_5;
 pivot_a = *arg_3;
 pivot_b = *arg_4;
 c_transformed_point local_0, local_1;
 local_0.transform(&arg_1->m_motion->m_transform, arg_3);
 local_1.transform(&(*local_5)->m_motion->m_transform, arg_4);
 __m128 local_2 = _mm_sub_ps(local_0.value, local_1.value);
 local_2 = _mm_mul_ps(local_2, local_2);
 __m128 local_3 = _mm_add_ss(_mm_shuffle_ps(local_2, local_2, 0x55), local_2);
 local_2 = _mm_add_ss(_mm_shuffle_ps(local_2, local_2, 0xaa), local_3);
 local_2 = _mm_sqrt_ss(local_2);
 real local_4;
 _mm_store_ss(&local_4, local_2);
 rest_length = local_4;
}
