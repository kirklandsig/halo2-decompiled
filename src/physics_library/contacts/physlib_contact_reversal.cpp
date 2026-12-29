// @flags /O2 /GL-
// When a collision query swaps the bodies, these collectors restore the caller's order,
// reverse the normal and pass back the receiving collector's limit for ending the search early.

#include "physlib_flip_collectors.h"

enum
{
	k_shuffle_broadcast_x = 0
};

extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4];

static inline __m128 physlib_flip_broadcast_distance(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_broadcast_x);
}

// Moves the contact point to the other body and forwards the hit with the bodies swapped.
// The fourth position component gives the distance to move along the normal.
// @retail 0x3018f0
void c_physlib_flip_point_collector::add(s_physlib_collision_point const *hit)
{
	s_physlib_collision_point flipped;
	flipped.body_a = hit->body_b;
	flipped.body_b = hit->body_a;
	flipped.position = _mm_add_ps(hit->position, _mm_mul_ps(physlib_flip_broadcast_distance(hit->position.m128_f32[3]), hit->normal));
	flipped.position.m128_f32[3] = hit->position.m128_f32[3];
	flipped.normal = _mm_xor_ps(hit->normal, *(const __m128 *)g_physlib_vector_sign_mask);
	collector->add(&flipped);
	early_out = collector->early_out;
}

// Moves the hit back into the original cast's frame and forwards it with the bodies swapped.
// The fourth position component scales the original cast displacement. It holds the hit fraction
// for a sweep and the signed separation for a contact reported at the start of the cast.
// @retail 0x301970
void c_physlib_flip_cast_collector::add(s_physlib_collision_point const *hit)
{
	s_physlib_collision_point flipped;
	flipped.body_a = hit->body_b;
	flipped.body_b = hit->body_a;
	flipped.position = _mm_add_ps(hit->position, _mm_mul_ps(physlib_flip_broadcast_distance(hit->position.m128_f32[3]), displacement));
	flipped.position.m128_f32[3] = hit->position.m128_f32[3];
	flipped.normal = _mm_xor_ps(hit->normal, *(const __m128 *)g_physlib_vector_sign_mask);
	collector->add(&flipped);
	early_out = collector->early_out;
}
