// @flags /O2 /GL-
// Havok (third-party physics library): adding an entry to a table of at most
// eight unless it is there already, giving its index or -1.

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
	int havok_box_insert_feature_pair(long arg_0, long arg_1, const s_havok_box_feature_entry *entry);
};

// Appends a feature pair and returns its index, or -1 for a duplicate or a full manifold.
// @retail 0x308200
int c_havok_box_feature_set::havok_box_insert_feature_pair(long arg_0, long arg_1, const s_havok_box_feature_entry *entry)
{
	int index = count;
	if (index > 8)
	{
		return -1;
	}
	if (!contains((const s_havok_box_feature_pair *)entry).value && index < 8)
	{
		entries[index] = *entry;
		count++;
		return index;
	}
	return -1;
}
