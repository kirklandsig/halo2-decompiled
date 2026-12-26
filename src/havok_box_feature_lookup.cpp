// @flags /O2 /GL-
// Havok (third-party physics library): looks up a contact in the manifold of a pair of boxes by the pair of
// box features that touch.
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
};

// Tells whether the manifold already holds a contact of this pair of features.
// @retail 0x3058b0
s_havok_box_feature_result c_havok_box_feature_set::contains(const s_havok_box_feature_pair *pair) const
{
	for (int i = count - 1; i >= 0; i--)
	{
		if (entries[i].first == pair->first && entries[i].second == pair->second)
		{
			return s_havok_box_feature_result(true);
		}
	}
	return s_havok_box_feature_result(false);
}
