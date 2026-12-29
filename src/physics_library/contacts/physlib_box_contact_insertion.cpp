// @flags /O2 /GL-
// Adds contacts to a box pair's manifold, the list of up to eight contacts saved between steps. A
// contact pairs a corner with a face or one edge with another. Start at
// physlib_box_add_manifold_contact, which adds one contact. The two corner tests after it look for
// more contacts where a side of one box faces a side of the other. They run when
// physlib_box_expand_contact_manifold in physlib_box_contact_generation.cpp asks for them.
#include "physlib_box_manifold.h"
#include "physlib_box_contact_candidate.h"
#include "sphere_box_contact.h"
#include <float.h>
#include <xmmintrin.h>
#include "physlib_growable_array.h"
#include "physlib_triangle_distance_queries.h"
#include "physlib_shape_type_names.h"

// The bits of a key's corner_or_edge outside bits 4 to 7. Bits 4 to 6 select the corner. The corner tests
// OR the other bits in once more, although flipping a corner never changes them.
#define k_physlib_box_non_corner_bits_mask 0xff0f

// Takes a corner from its own box's frame into the world.
inline __m128 physlib_box_corner_to_world(s_physlib_box_contact_transform const *transform, __m128 const &point)
{
	__m128 z = _mm_add_ps(_mm_mul_ps(transform->rotation[2], _mm_shuffle_ps(point, point, k_physlib_splat_z)), transform->translation);
	__m128 y = _mm_mul_ps(transform->rotation[1], _mm_shuffle_ps(point, point, k_physlib_splat_y));
	__m128 x = _mm_mul_ps(transform->rotation[0], _mm_shuffle_ps(point, point, k_physlib_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// A contact in the world; the fourth component of point is the distance.
struct s_physlib_box_contact_record
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_box_contact_array, s_physlib_box_contact_record);

// The contact manager. add_contact returns the id of the new contact, or
// k_physlib_contact_id_none when it refuses it.
class c_physlib_box_contact_allocator
{
public:
	virtual void destructor_slot() {}
	virtual unsigned short add_contact(long first, long second, long collision_input, s_physlib_box_contact_record *contact) { return 0; }
};

// Clears the sign bits of a vector's components.
extern __declspec(align(16)) const unsigned long g_physlib_vector_absolute_value_mask[4];

// Tries to add a contact to the manifold and output list and writes its ID into key on success.
// Nothing is added if the manifold already has these two features or eight contacts. The full flag is not tested.
// A corner is also skipped if it lies within contact_tolerance of a point the first loop compares it with.
// If the pair had a contact before, the new normal must turn less than 90 degrees from the previous one's.
// A contact that turns further or gets no ID from the contact manager is taken out again, which clears full.
// @retail 0x305f60
void c_physlib_box_contact_generator::physlib_box_add_manifold_contact(c_physlib_box_feature_table *table, s_physlib_box_contact_candidate const *feature, s_physlib_box_feature_key *key)
{
	if (key->face_axis_or_first_edge <= k_physlib_box_second_face_axis_last)
	{
		__m128 point;
		if (key->face_axis_or_first_edge <= k_physlib_box_first_face_axis_last)
		{
			point = physlib_box_corner_to_world(second_transform, feature->second_point);
		}
		else
		{
			point = physlib_box_corner_to_world(first_transform, feature->first_point);
		}
		// Index i picks a face contact of this pair from the manifold, but the distance is measured to point i of
		// the output list. The two are the same contact only if this pair's contacts begin the list. After the
		// contacts of other pairs, the point belongs to one of those, as in the original.
		// physlib_box_expand_contact_manifold starts at size - count instead.
		for (int i = 0; i < table->count; i++)
		{
			if (table->keys[i].face_axis_or_first_edge <= k_physlib_box_second_face_axis_last)
			{
				__m128 offset = _mm_sub_ps(point, (*contacts)->data[i].point);
				__m128 squares = _mm_mul_ps(offset, offset);
				float distance_squared;
				_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
					_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares)));
				if (distance_squared <= contact_tolerance * contact_tolerance + FLT_EPSILON)
				{
					return;
				}
			}
		}
	}
	// Insert the feature pair into the manifold if there is room and it is not already present.
	if (table->count >= k_physlib_box_manifold_capacity)
	{
		return;
	}
	// The insertion view reads the same three words as two features and a contact ID.
	int index = ((c_physlib_box_feature_set *)table)->physlib_box_insert_feature_pair(
		first_body, second_body, (s_physlib_box_feature_entry const *)key);
	if (index < 0)
	{
		return;
	}
	// Build the world-space contact point and normal in the next slot of the output list.
	// Each builder reads this generator, the key and the candidate through the fields for that kind of contact.
	s_physlib_box_contact_record *contact = &(*contacts)->next_slot();
	int face_axis_or_first_edge = feature->face_axis_or_first_edge;
	if (face_axis_or_first_edge <= k_physlib_box_first_face_axis_last)
	{
		((c_physlib_first_face_contact const *)this)->physlib_box_first_face_contact(
			(s_physlib_first_face_contact *)contact, (s_physlib_first_face_key const *)key,
			(s_physlib_first_face_feature const *)feature);
	}
	else if (face_axis_or_first_edge <= k_physlib_box_second_face_axis_last)
	{
		((c_physlib_second_face_contact const *)this)->physlib_box_second_face_contact(
			(s_physlib_second_face_contact *)contact, (s_physlib_second_face_key const *)key,
			(s_physlib_second_face_feature const *)feature);
	}
	else
	{
		((c_physlib_edge_contact_builder const *)this)->physlib_box_transform_edge_contact(
			(s_physlib_world_edge_contact *)contact, (s_physlib_edge_contact_key const *)key,
			(s_physlib_local_edge_contact const *)feature);
	}
	// A first contact of the pair has nothing to compare with. Any later one is dropped if its normal turns
	// 90 degrees or more from that of the contact before it, which is this pair's own.
	if (table->count > 1)
	{
		s_physlib_box_contact_array *list = *contacts;
		__m128 products = _mm_mul_ps(list->data[list->size - 2].normal, contact->normal);
		float dot;
		_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(products, products, k_physlib_splat_z),
			_mm_add_ss(_mm_shuffle_ps(products, products, k_physlib_splat_y), products)));
		if (dot <= 0.0f)
		{
			(*contacts)->size--;
			((c_physlib_box_contact_manifold *)table)->remove(index, first_body, second_body);
			return;
		}
	}
	// Register the contact with the contact manager and record its id, rolling back if refused.
	unsigned short id = owner->add_contact(first_body, second_body, collision_input, contact);
	table->keys[index].id = id;
	if (id == k_physlib_contact_id_none)
	{
		(*contacts)->size--;
		((c_physlib_box_contact_manifold *)table)->remove(index, first_body, second_body);
		return;
	}
	key->id = id;
	contact->id = table->keys[index].id;
	if (key->face_axis_or_first_edge <= k_physlib_box_second_face_axis_last)
	{
		table->face_contact_count++;
	}
}

// Tests four corners of the second box against one face of the first and tries to add those close enough to it.
// key names the face and one of the corners. The mask holds one coordinate of the second box's corners fixed,
// so that all four lie on its side that faces the first box.
// A corner must lie strictly inside first_bounds, the first box enlarged by the contact tolerance. Its
// separation may fall no more than one float epsilon below minimum_separation. The caller calculates that limit
// once for both corner tests: the smallest separation among the contacts the pair has by then,
// a newly inserted one included, but at most 1.
// @retail 0x3061c0
void c_physlib_box_contact_generator::physlib_box_test_second_corners(c_physlib_box_feature_table *table, s_physlib_box_feature_key key,
	unsigned short fixed_coordinate_mask, float minimum_separation)
{
	for (int k = 0; k < k_physlib_box_corner_flip_table_size; k++)
	{
		unsigned short const flip = g_physlib_box_corner_flip_table[k];
		if ((flip & fixed_coordinate_mask) != 0)
		{
			continue;
		}
		s_physlib_box_feature_key corner = key;
		corner.corner_or_edge = (unsigned short)((key.corner_or_edge ^ flip) | (corner.corner_or_edge & k_physlib_box_non_corner_bits_mask));
		// The corner test checks the saved keys directly to match the original's code.
		for (int i = table->count - 1; i >= 0; i--)
		{
			if (table->keys[i].face_axis_or_first_edge == corner.face_axis_or_first_edge && table->keys[i].corner_or_edge == corner.corner_or_edge)
			{
				goto next;
			}
		}
		s_physlib_box_contact_candidate feature;
		((c_physlib_second_corner_decoder const *)this)->physlib_box_decode_second_corner(
			(s_physlib_second_box_corner *)&feature, (s_physlib_second_corner_key const *)&corner);
		__m128 const magnitude = _mm_and_ps(feature.first_point, *(__m128 const *)g_physlib_vector_absolute_value_mask);
		if ((_mm_movemask_ps(_mm_cmplt_ps(magnitude, first_bounds)) & k_physlib_vector_xyz_mask) != k_physlib_vector_xyz_mask)
		{
			continue;
		}
		// face_sign selects the side of the first box that faces the second. A gap gives a positive separation.
		feature.separation = feature.face_sign * feature.first_point.m128_f32[feature.face_axis_or_first_edge] - first_extents.m128_f32[feature.face_axis_or_first_edge];
		if (feature.separation >= minimum_separation - FLT_EPSILON)
		{
			physlib_box_add_manifold_contact(table, &feature, &corner);
		}
next:;
	}
}

// Tests four corners of the first box against one face of the second and tries to add those close enough to it.
// Here the mask fixes a coordinate of the first box's corners and second_bounds, the second box enlarged by
// the contact tolerance, limits them. minimum_separation is the value the test above received. Contacts
// added by that test do not change it.
// @retail 0x3062e0
void c_physlib_box_contact_generator::physlib_box_test_first_corners(c_physlib_box_feature_table *table, s_physlib_box_feature_key key,
	unsigned short fixed_coordinate_mask, float minimum_separation)
{
	for (int k = 0; k < k_physlib_box_corner_flip_table_size; k++)
	{
		unsigned short const flip = g_physlib_box_corner_flip_table[k];
		if ((flip & fixed_coordinate_mask) != 0)
		{
			continue;
		}
		s_physlib_box_feature_key corner = key;
		corner.corner_or_edge = (unsigned short)((key.corner_or_edge ^ flip) | (corner.corner_or_edge & k_physlib_box_non_corner_bits_mask));
		// The corner test checks the saved keys directly to match the original's code.
		for (int i = table->count - 1; i >= 0; i--)
		{
			if (table->keys[i].face_axis_or_first_edge == corner.face_axis_or_first_edge && table->keys[i].corner_or_edge == corner.corner_or_edge)
			{
				goto next;
			}
		}
		s_physlib_box_contact_candidate feature;
		((c_physlib_first_corner_decoder const *)this)->physlib_box_decode_first_corner(
			(s_physlib_first_box_corner *)&feature, (s_physlib_first_corner_key const *)&corner);
		__m128 const magnitude = _mm_and_ps(feature.second_point,
			*(__m128 const *)g_physlib_vector_absolute_value_mask);
		if ((_mm_movemask_ps(_mm_cmplt_ps(magnitude, second_bounds)) & k_physlib_vector_xyz_mask) != k_physlib_vector_xyz_mask)
		{
			continue;
		}
		int const axis = feature.face_axis_or_first_edge - k_physlib_box_second_face_axis_base;
		// face_sign points from the first box to the second, so the second box's facing side is the opposite one.
		feature.separation = -(feature.face_sign * feature.second_point.m128_f32[axis]) - second_extents.m128_f32[axis];
		if (feature.separation >= minimum_separation - FLT_EPSILON)
		{
			physlib_box_add_manifold_contact(table, &feature, &corner);
		}
next:;
	}
}
