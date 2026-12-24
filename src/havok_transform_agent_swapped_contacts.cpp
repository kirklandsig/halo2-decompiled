// @flags /O2 /GL-
// Havok (third-party physics library): passing a query on with the two sides
// swapped, then turning round the normals of the results it added.
#include <xmmintrin.h>

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

struct s_havok_transform_query_side;

struct s_havok_transform_contact
{
	__m128 field_0;
	__m128 normal;
	__m128 field_20;
};

struct s_havok_transform_contact_array
{
	s_havok_transform_contact *data;
	long size;
};

class c_havok_transform_agent_view
{
public:
	void havok_transform_agent_collect_contacts(s_havok_transform_query_side const *description, long arg_1, long arg_2, long arg_3);
	void havok_transform_agent_collect_contacts_swapped(long arg_1, s_havok_transform_query_side const *description, long arg_3, s_havok_transform_contact_array **hits);
};

// Collects contacts through the agent of a transform shape given second and flips their normals.
// @retail 0x2ed460
void c_havok_transform_agent_view::havok_transform_agent_collect_contacts_swapped(long arg_1, s_havok_transform_query_side const *description, long arg_3, s_havok_transform_contact_array **hits)
{
	long i = (*hits)->size;
	havok_transform_agent_collect_contacts(description, arg_1, arg_3, (long)hits);
	for (; i < (*hits)->size; i++)
	{
		(*hits)->data[i].normal = _mm_xor_ps((*hits)->data[i].normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
