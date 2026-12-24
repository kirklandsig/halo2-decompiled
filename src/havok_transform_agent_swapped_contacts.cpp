// @flags /O2 /GL-
// When the transform shape comes second, Havok collects contacts with the child first.
// Only contacts added by this call need their normals reversed.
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
	void havok_transform_agent_collect_contacts(s_havok_transform_query_side const *description, long b, long input, long hits);
	void havok_transform_agent_collect_contacts_swapped(long other, s_havok_transform_query_side const *description, long input, s_havok_transform_contact_array **hits);
};

// @retail 0x2ed460
void c_havok_transform_agent_view::havok_transform_agent_collect_contacts_swapped(long other, s_havok_transform_query_side const *description, long input, s_havok_transform_contact_array **hits)
{
	long i = (*hits)->size;
	havok_transform_agent_collect_contacts(description, other, input, (long)hits);
	for (; i < (*hits)->size; i++)
	{
		(*hits)->data[i].normal = _mm_xor_ps((*hits)->data[i].normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
