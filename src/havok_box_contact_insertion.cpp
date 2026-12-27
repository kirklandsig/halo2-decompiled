// @flags /O2 /GL-
// Havok (third-party physics library): adds contacts to a box pair's manifold, the list of up to
// eight contacts saved between steps. A contact pairs a corner with a face or one edge with another.
// Nearby corners are tried here too.
#include "havok_box_manifold.h"
#include "havok_box_contact_candidate.h"
#include "sphere_box_contact.h"
#include <float.h>
#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "havok_triangle_distance_queries.h"
#include "havok_shape_type_names.h"

#define k_havok_box_non_corner_bits_mask 0xff0f

// Takes a corner from its own box's frame into the world.
inline __m128 havok_box_corner_to_world(s_havok_box_contact_transform const *transform, __m128 const &point)
{
	__m128 z = _mm_add_ps(_mm_mul_ps(transform->rotation[2], _mm_shuffle_ps(point, point, k_havok_splat_z)), transform->translation);
	__m128 y = _mm_mul_ps(transform->rotation[1], _mm_shuffle_ps(point, point, k_havok_splat_y));
	__m128 x = _mm_mul_ps(transform->rotation[0], _mm_shuffle_ps(point, point, k_havok_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// A contact in the world; the fourth component of point is the distance.
struct s_havok_box_contact_record
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_box_contact_array, s_havok_box_contact_record);

// The contact manager. add_contact returns the id of the new contact, or 0xffff when it refuses it.
class c_havok_box_contact_allocator
{
public:
	virtual void destructor_slot() {}
	virtual unsigned short add_contact(long first, long second, long collision_input, s_havok_box_contact_record *contact) { return 0; }
};

// Clears the sign bits of a vector's components.
extern __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4];
#define havok_vector_absolute_mask g_havok_vector_absolute_value_mask

// Tries to add a contact to the manifold and output list and writes its id into the key on success.
// It skips a face contact if its point is too close to a face contact in the output.
// It also skips duplicate features and stops if the manifold is full.
// It removes the new contact if its normal differs from the preceding normal by 90 degrees
// or more or if it gets no id. Removal also clears the manifold's completion flag.
// @retail 0x305f60
void c_havok_box_contact_generator::havok_box_add_manifold_contact(c_havok_box_feature_table *table, s_havok_box_contact_candidate const *feature, s_havok_box_feature_key *key)
{
	if (key->face_axis_or_first_edge <= k_havok_box_second_face_axis_last)
	{
		__m128 point;
		if (key->face_axis_or_first_edge <= k_havok_box_first_face_axis_last)
		{
			point = havok_box_corner_to_world(second_transform, feature->second_point);
		}
		else
		{
			point = havok_box_corner_to_world(first_transform, feature->first_point);
		}
		// As in the original, starting at zero can test another pair's points. Expansion starts at size - count.
		for (int i = 0; i < table->count; i++)
		{
			if (table->keys[i].face_axis_or_first_edge <= k_havok_box_second_face_axis_last)
			{
				__m128 offset = _mm_sub_ps(point, (*contacts)->data[i].point);
				__m128 squares = _mm_mul_ps(offset, offset);
				float distance_squared;
				_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_havok_splat_z),
					_mm_add_ss(_mm_shuffle_ps(squares, squares, k_havok_splat_y), squares)));
				if (distance_squared <= contact_tolerance * contact_tolerance + FLT_EPSILON)
				{
					return;
				}
			}
		}
	}
	// Insert the feature pair into the manifold if there is room and it is not already present.
	if (table->count >= k_havok_box_manifold_capacity)
	{
		return;
	}
	// The insertion view reads the same three words as two features and a contact ID.
	int index = ((c_havok_box_feature_set *)table)->havok_box_insert_feature_pair(
		first_body, second_body, (s_havok_box_feature_entry const *)key);
	if (index < 0)
	{
		return;
	}
	// Build the world-space contact point and normal in the next slot of the output list.
	// Each builder reads the key and candidate through the fields for that kind of contact.
	s_havok_box_contact_record *contact = &(*contacts)->next_slot();
	int kind = feature->kind;
	if (kind <= k_havok_box_first_face_axis_last)
	{
		((c_havok_first_face_contact const *)this)->havok_box_first_face_contact(
			(s_havok_first_face_contact *)contact, (s_havok_first_face_key const *)key,
			(s_havok_first_face_feature const *)feature);
	}
	else if (kind <= k_havok_box_second_face_axis_last)
	{
		((c_havok_second_face_contact const *)this)->havok_box_second_face_contact(
			(s_havok_second_face_contact *)contact, (s_havok_second_face_key const *)key,
			(s_havok_second_face_feature const *)feature);
	}
	else
	{
		((c_havok_edge_contact_builder const *)this)->havok_box_transform_edge_contact(
			(s_havok_world_edge_contact *)contact, (s_havok_edge_contact_key const *)key,
			(s_havok_local_edge_contact const *)feature);
	}
	// Drop the contact if its normal faces 90 degrees or more away from the preceding contact's normal.
	if (table->count > 1)
	{
		s_havok_box_contact_array *list = *contacts;
		__m128 products = _mm_mul_ps(list->data[list->size - 2].normal, contact->normal);
		float dot;
		_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(products, products, k_havok_splat_z),
			_mm_add_ss(_mm_shuffle_ps(products, products, k_havok_splat_y), products)));
		if (dot <= 0.0f)
		{
			(*contacts)->size--;
			((c_havok_box_contact_manifold *)table)->remove(index, first_body, second_body);
			return;
		}
	}
	// Register the contact with the contact manager and record its id, rolling back if refused.
	unsigned short id = owner->add_contact(first_body, second_body, collision_input, contact);
	table->keys[index].id = id;
	if (id == k_havok_contact_id_none)
	{
		(*contacts)->size--;
		((c_havok_box_contact_manifold *)table)->remove(index, first_body, second_body);
		return;
	}
	key->id = id;
	contact->id = table->keys[index].id;
	if (key->face_axis_or_first_edge <= k_havok_box_second_face_axis_last)
	{
		table->face_contact_count++;
	}
}

// Tests corners of the second box against the same face of the first. Each mask bit (0x10, 0x20 or 0x40)
// holds one coordinate fixed. The flip table includes zero, so the four corners include the starting
// corner. The caller supplies the smallest saved separation capped at 1 as minimum_separation. A new corner must
// lie strictly inside the bounds and have separation at least minimum_separation minus one float epsilon.
// @retail 0x3061c0
void c_havok_box_contact_generator::havok_box_test_second_corners(c_havok_box_feature_table *table, s_havok_box_feature_key key,
	unsigned short fixed_coordinate_mask, float minimum_separation)
{
	for (int k = 0; k < k_havok_box_corner_flip_table_size; k++)
	{
		unsigned short const flip = g_havok_box_corner_flip_table[k];
		if ((flip & fixed_coordinate_mask) != 0)
		{
			continue;
		}
		s_havok_box_feature_key corner = key;
		corner.corner_or_edge = (unsigned short)((key.corner_or_edge ^ flip) | (corner.corner_or_edge & k_havok_box_non_corner_bits_mask));
		// The corner test checks the saved keys directly to match the original's code.
		for (int i = table->count - 1; i >= 0; i--)
		{
			if (table->keys[i].face_axis_or_first_edge == corner.face_axis_or_first_edge && table->keys[i].corner_or_edge == corner.corner_or_edge)
			{
				goto next;
			}
		}
		s_havok_box_contact_candidate feature;
		((c_havok_second_corner_decoder const *)this)->havok_box_decode_second_corner(
			(s_havok_second_box_corner *)&feature, (s_havok_second_corner_key const *)&corner);
		__m128 const magnitude = _mm_and_ps(feature.first_point, *(__m128 const *)havok_vector_absolute_mask);
		if ((_mm_movemask_ps(_mm_cmplt_ps(magnitude, first_bounds)) & k_havok_vector_xyz_mask) != k_havok_vector_xyz_mask)
		{
			continue;
		}
		feature.separation = feature.face_sign * feature.first_point.m128_f32[feature.kind] - first_extents.m128_f32[feature.kind];
		if (feature.separation >= minimum_separation - FLT_EPSILON)
		{
			havok_box_add_manifold_contact(table, &feature, &corner);
		}
next:;
	}
}

// Tests the first box's corners against a face of the second using the first box's mask and the same separation limit.
// @retail 0x3062e0
void c_havok_box_contact_generator::havok_box_test_first_corners(c_havok_box_feature_table *table, s_havok_box_feature_key key,
	unsigned short fixed_coordinate_mask, float minimum_separation)
{
	for (int k = 0; k < k_havok_box_corner_flip_table_size; k++)
	{
		unsigned short const flip = g_havok_box_corner_flip_table[k];
		if ((flip & fixed_coordinate_mask) != 0)
		{
			continue;
		}
		s_havok_box_feature_key corner = key;
		corner.corner_or_edge = (unsigned short)((key.corner_or_edge ^ flip) | (corner.corner_or_edge & k_havok_box_non_corner_bits_mask));
		// The corner test checks the saved keys directly to match the original's code.
		for (int i = table->count - 1; i >= 0; i--)
		{
			if (table->keys[i].face_axis_or_first_edge == corner.face_axis_or_first_edge && table->keys[i].corner_or_edge == corner.corner_or_edge)
			{
				goto next;
			}
		}
		s_havok_box_contact_candidate feature;
		((c_havok_first_corner_decoder const *)this)->havok_box_decode_first_corner(
			(s_havok_first_box_corner *)&feature, (s_havok_first_corner_key const *)&corner);
		__m128 const magnitude = _mm_and_ps(feature.second_point, *(__m128 const *)havok_vector_absolute_mask);
		if ((_mm_movemask_ps(_mm_cmplt_ps(magnitude, second_bounds)) & k_havok_vector_xyz_mask) != k_havok_vector_xyz_mask)
		{
			continue;
		}
		int const axis = feature.kind - k_havok_box_second_face_axis_base;
		feature.separation = -(feature.face_sign * feature.second_point.m128_f32[axis]) - second_extents.m128_f32[axis];
		if (feature.separation >= minimum_separation - FLT_EPSILON)
		{
			havok_box_add_manifold_contact(table, &feature, &corner);
		}
next:;
	}
}
