#include "base_definitions.h"
#include "havok_components.h"
#include <math.h>
// @flags /O2 /arch:SSE /Gr

PRIVATE __forceinline void havok_vector_normalize(__m128 *arg_0)
{
 __m128 local_0 = *arg_0;
 __m128 local_1 = _mm_mul_ps(local_0, local_0);
 __m128 local_2 = _mm_add_ss(_mm_shuffle_ps(local_1, local_1, 0xaa),
  _mm_add_ss(_mm_shuffle_ps(local_1, local_1, 0x55), local_1));
 __m128 local_3 = _mm_rsqrt_ss(local_2);
 __m128 local_4 = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(local_2, local_3), local_3));
 __m128 local_5 = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), local_3), local_4);
 *arg_0 = _mm_mul_ps(_mm_shuffle_ps(local_5, local_5, 0), local_0);
}

struct s_havok_ragdoll_frames
{
 hkRigidBody *body_a;
 hkRigidBody *body_b;
 __m128 pivot_a;
 __m128 pivot_b;
 __m128 plane_axis_a;
 __m128 plane_axis_b;
 __m128 twist_axis_a;
 __m128 twist_axis_b;
 void havok_ragdoll_frames_initialize(hkRigidBody *arg_1, hkRigidBody *arg_2,
  __m128 const *arg_3, __m128 const *arg_4, __m128 const *arg_5,
  __m128 const *arg_6, __m128 const *arg_7, __m128 const *arg_8);
};

// Sets both bodies and pivots and normalizes the twist and plane axes for each side of a ragdoll joint.
// @retail 0x1ce700
void s_havok_ragdoll_frames::havok_ragdoll_frames_initialize(hkRigidBody *arg_1, hkRigidBody *arg_2,
 __m128 const *arg_3, __m128 const *arg_4, __m128 const *arg_5,
 __m128 const *arg_6, __m128 const *arg_7, __m128 const *arg_8)
{
 hkRigidBody *const *local_0 = &arg_2;
 body_a = arg_1;
 body_b = *local_0;
 pivot_a = *arg_3;
 pivot_b = *arg_4;
 plane_axis_a = *arg_5;
 havok_vector_normalize(&plane_axis_a);
 plane_axis_b = *arg_6;
 havok_vector_normalize(&plane_axis_b);
 twist_axis_a = *arg_7;
 havok_vector_normalize(&twist_axis_a);
 twist_axis_b = *arg_8;
 havok_vector_normalize(&twist_axis_b);
}

struct s_havok_limited_hinge_frames
{
 hkRigidBody *body_a;
 hkRigidBody *body_b;
 __m128 pivot_a;
 __m128 pivot_b;
 __m128 axle_a;
 __m128 axle_b;
 __m128 perpendicular_a;
 __m128 reference_a;
 __m128 reference_b;
 void havok_limited_hinge_frames_initialize(hkRigidBody *arg_1, hkRigidBody *arg_2,
  __m128 const *arg_3, __m128 const *arg_4, __m128 const *arg_5,
  __m128 const *arg_6, __m128 const *arg_7, __m128 const *arg_8);
};

PRIVATE __forceinline __m128 havok_vector_cross_product(__m128 arg_1, __m128 arg_0)
{
 __m128 local_0 = _mm_mul_ps(_mm_shuffle_ps(arg_1, arg_1, 0xd2), _mm_shuffle_ps(arg_0, arg_0, 0xc9));
 __m128 local_1 = _mm_mul_ps(_mm_shuffle_ps(arg_1, arg_1, 0xc9), _mm_shuffle_ps(arg_0, arg_0, 0xd2));
 return _mm_sub_ps(local_1, local_0);
}

// Stores both bodies and pivots, normalizes the hinge and reference axes and derives a perpendicular axis.
// @retail 0x1ce2f0
void s_havok_limited_hinge_frames::havok_limited_hinge_frames_initialize(hkRigidBody *arg_1, hkRigidBody *arg_2,
 __m128 const *arg_3, __m128 const *arg_4, __m128 const *arg_5,
 __m128 const *arg_6, __m128 const *arg_7, __m128 const *arg_8)
{
 hkRigidBody *const *local_0 = &arg_2;
 body_a = arg_1;
 body_b = *local_0;
 pivot_a = *arg_3;
 pivot_b = *arg_4;
 axle_a = *arg_5;
 axle_b = *arg_6;
 havok_vector_normalize(&axle_a);
 havok_vector_normalize(&axle_b);
 reference_a = *arg_7;
 havok_vector_normalize(&reference_a);
 __m128 const *const *local_1 = &arg_8;
 reference_b = **local_1;
 havok_vector_normalize(&reference_b);
 perpendicular_a = havok_vector_cross_product(reference_a, axle_a);
}

struct s_havok_hinge_frames
{
 hkRigidBody *body_a;
 hkRigidBody *body_b;
 __m128 pivot_a;
 __m128 pivot_b;
 __m128 axle_b;
 __m128 first_perpendicular_a;
 __m128 second_perpendicular_a;
 void havok_hinge_frames_initialize(hkRigidBody *arg_1, hkRigidBody *arg_2,
  __m128 const *arg_3, __m128 const *arg_4, __m128 const *arg_5, __m128 const *arg_6);
};

// Stores both bodies and pivots and builds two perpendicular directions around the first hinge axis.
// @retail 0x1ce4f0
void s_havok_hinge_frames::havok_hinge_frames_initialize(hkRigidBody *arg_1, hkRigidBody *arg_2,
 __m128 const *arg_3, __m128 const *arg_4, __m128 const *arg_5, __m128 const *arg_6)
{
 hkRigidBody *const *local_0 = &arg_2;
 body_a = arg_1;
 body_b = *local_0;
 pivot_a = *arg_3;
 pivot_b = *arg_4;
 __m128 local_1 = *arg_5;
 axle_b = *arg_6;
 havok_vector_normalize(&local_1);
 havok_vector_normalize(&axle_b);
 real local_2 = fabsf(((real *)&local_1)[0]);
 real local_3 = fabsf(((real *)&local_1)[1]);
 real local_4 = fabsf(((real *)&local_1)[2]);
 long local_5 = 0, local_6 = 1, local_7 = 2;

 if (local_2 > local_3)
 {
  local_6 = 0;
  local_5 = 1;
  local_2 = local_3;
 }
 if (local_2 > local_4)
 {
  local_7 = local_5;
  local_5 = 2;
 }
 real *local_9 = (real *)&first_perpendicular_a;
 local_9[local_5] = 0.0f;
 local_9[local_6] = ((real *)&local_1)[local_7];
 local_9[local_7] = -((real *)&local_1)[local_6];
 havok_vector_normalize(&first_perpendicular_a);
 second_perpendicular_a = havok_vector_cross_product(local_1, first_perpendicular_a);
}

struct s_havok_rotation_matrix
{
 hkRotation field_0;
 void havok_rotation_multiply(hkRotation const *arg_0, hkRotation const *arg_1);
};

struct s_havok_prismatic_frames
{
 hkRigidBody *body_a;
 hkRigidBody *body_b;
 __m128 pivot_a;
 __m128 pivot_b;
 __m128 axis_a;
 __m128 axis_b;
 __m128 perpendicular_b;
 s_havok_rotation_matrix relative_rotation;
 void havok_prismatic_frames_initialize(hkRigidBody *arg_1, hkRigidBody *arg_2,
  __m128 const *arg_3, __m128 const *arg_4, __m128 const *arg_5,
  __m128 const *arg_6, __m128 const *arg_7, __m128 const *arg_8);
};

// Sets the slider pivots and axes and computes the rotation between the two joint frames.
// @retail 0x1ce970
void s_havok_prismatic_frames::havok_prismatic_frames_initialize(hkRigidBody *arg_1, hkRigidBody *arg_2,
 __m128 const *arg_3, __m128 const *arg_4, __m128 const *arg_5,
 __m128 const *arg_6, __m128 const *arg_7, __m128 const *arg_8)
{
 hkRigidBody *const *local_0 = &arg_2;
 body_a = arg_1;
 body_b = *local_0;
 pivot_a = *arg_3;
 pivot_b = *arg_4;
 axis_a = *arg_5;
 axis_b = *arg_6;
 havok_vector_normalize(&axis_a);
 havok_vector_normalize(&axis_b);
 __m128 local_1 = *arg_7;
 perpendicular_b = *arg_8;
 havok_vector_normalize(&local_1);
 havok_vector_normalize(&perpendicular_b);
 __m128 local_2 = havok_vector_cross_product(axis_b, perpendicular_b);
 hkRotation local_3, local_4;
 local_3.m_col0.m_quad = _mm_load_ps((real const *)&axis_a);
 local_3.m_col1.m_quad = local_1;
 local_3.m_col2.m_quad = havok_vector_cross_product(axis_a, local_1);
 local_4.m_col0.set(((real *)&axis_b)[0], ((real *)&perpendicular_b)[0], ((real *)&local_2)[0]);
 local_4.m_col1.set(((real *)&axis_b)[1], ((real *)&perpendicular_b)[1], ((real *)&local_2)[1]);
 local_4.m_col2.set(((real *)&axis_b)[2], ((real *)&perpendicular_b)[2], ((real *)&local_2)[2]);
 relative_rotation.havok_rotation_multiply(&local_3, &local_4);
}
