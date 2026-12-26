// @flags /O2 /GL-
// Havok checks an object's type and its parent types to decide how to add it to the physics world.

struct s_havok_type_check_result
{
	bool value;

	s_havok_type_check_result(bool value_)
	{
		value = value_;
	}
};

// A short view of c_havok_type_descriptor. The link at offset 0xc is its parent.
class c_havok_type_chain_entry
{
public:
	long field_0;
	long field_4;
	long field_8;
	c_havok_type_chain_entry *next;
};

class c_havok_typed_object
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual c_havok_type_chain_entry *get_first() = 0;
};

class c_havok_type_check : public c_havok_type_chain_entry
{
public:
	s_havok_type_check_result is_in(c_havok_typed_object *owner) const;
};

// A match requires the same descriptor address. The search includes the object's own type.
// @retail 0x2d9710
s_havok_type_check_result c_havok_type_check::is_in(c_havok_typed_object *owner) const
{
	for (c_havok_type_chain_entry *link = owner->get_first(); link; link = link->next)
	{
		if (link == this)
		{
			return s_havok_type_check_result(true);
		}
	}
	return s_havok_type_check_result(false);
}
