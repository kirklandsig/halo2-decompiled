// @flags /O2 /GL-
// Havok (third-party physics library): adds the key of a contact to the manifold of a pair of boxes, which
// holds at most eight.
#include "havok_box_manifold_entry.h"

struct s_havok_box_feature_result
{
	bool value;

	s_havok_box_feature_result(bool value_)
	{
		value = value_;
	}
};

struct s_havok_box_feature_pair
{
	unsigned short first;
	unsigned short second;
};

// The pair of box features that touch forms the key. The contact's id (field_4) is stored alongside it.
struct s_havok_box_feature_entry
{
	unsigned short first;
	unsigned short second;
	unsigned short field_4;
};

class c_havok_box_feature_set
{
public:
	char unknown0[0x20];
	s_havok_box_feature_entry entries[k_havok_box_manifold_capacity];
	long face_contact_count;
	int count;

	s_havok_box_feature_result contains(const s_havok_box_feature_pair *pair) const;
	int havok_box_insert_feature_pair(long first_body, long second_body, const s_havok_box_feature_entry *entry);
};

// Appends a feature pair and returns its index, or -1 for a duplicate or a full manifold. The two bodies are
// not used. The caller updates face_contact_count for a face contact.
// @retail 0x308200
int c_havok_box_feature_set::havok_box_insert_feature_pair(long first_body, long second_body, const s_havok_box_feature_entry *entry)
{
	int index = count;
	if (index > k_havok_box_manifold_capacity)
	{
		return -1;
	}
	if (!contains((const s_havok_box_feature_pair *)entry).value && index < k_havok_box_manifold_capacity)
	{
		entries[index] = *entry;
		count++;
		return index;
	}
	return -1;
}
