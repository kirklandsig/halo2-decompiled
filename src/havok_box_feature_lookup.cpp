// @flags /O2 /GL-
// Havok (third-party physics library): whether a pair of ids is listed.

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
	s_havok_box_feature_entry entries[8];
	long field_50;
	int count;

	s_havok_box_feature_result contains(const s_havok_box_feature_pair *pair) const;
};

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
