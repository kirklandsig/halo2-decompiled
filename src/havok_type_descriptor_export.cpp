// @flags /O2 /GL-
// Havok writes a type descriptor into the eight-field record that its creation callback accepts.

struct s_havok_type_description
{
	long type_name;
	long callbacks;
	long parent_type;
	long description_size;
	long field_10;
	long field_14;
	long members;
	long member_count;
};

class c_havok_type_descriptor_values
{
public:
	long field_0;
	long field_4;
	long type_name;
	long parent_type;
	long callbacks;
	long description_size;
	long field_18;
	long field_1c;
	long members;
	long member_count;

	void get(s_havok_type_description *out) const;
};

// Only six fields are written. The declared item list and count keep their previous values,
// which are zero if the caller first clears the record with havok_type_description_construct.
// @retail 0x2d9570
void c_havok_type_descriptor_values::get(s_havok_type_description *out) const
{
	out->type_name = type_name;
	out->parent_type = parent_type;
	out->callbacks = callbacks;
	out->description_size = description_size;
	out->members = members;
	out->member_count = member_count;
}
