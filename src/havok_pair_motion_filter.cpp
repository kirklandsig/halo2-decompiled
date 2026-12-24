// @flags /O2 /GL-
// Havok (third-party physics library): an object that keeps the object it
// was made for, with one reference.
#include "havok_contact_factories.h"

// Creates a manager with a contact constraint for the two colliding entities in its world.
// @retail 0x319080
c_havok_contact_constraint_factory::c_havok_contact_constraint_factory(void *owner)
	: owner(owner)
{
}

class c_havok_filter_motion_source
{
public:
	virtual ~c_havok_filter_motion_source();
	virtual void slot_1() = 0;
	virtual void slot_2() = 0;
	virtual void slot_3() = 0;
	virtual void slot_4() = 0;
	virtual void slot_5() = 0;
	virtual long slot_6() = 0;
};

struct s_havok_pair_filter_entity
{
	char unknown0[0x3c];
	c_havok_filter_motion_source *motion_state;
	unsigned char is_stationary;
};

struct s_havok_pair_filter_collidable
{
	char unknown0[0x20];
	s_havok_pair_filter_entity const *owner;
};

struct s_havok_pair_filter_result
{
	unsigned char value;
	s_havok_pair_filter_result(unsigned char v) : value(v) {}
};

class c_havok_pair_motion_filter
{
public:
	s_havok_pair_filter_result havok_pair_has_immovable_body(s_havok_pair_filter_collidable const *a, s_havok_pair_filter_collidable const *b) const;
};

// Tells whether either body of a pair is fixed or has a motion that forces do not change.
// @retail 0x319230
s_havok_pair_filter_result c_havok_pair_motion_filter::havok_pair_has_immovable_body(s_havok_pair_filter_collidable const *a, s_havok_pair_filter_collidable const *b) const
{
	s_havok_pair_filter_entity const *first = a->owner;
	s_havok_pair_filter_entity const *&first_owner = first;
	s_havok_pair_filter_entity const *second = b->owner;
	unsigned char flag = first_owner->is_stationary;
	unsigned char &set = flag;
	if (set || second->is_stationary)
	{
		return s_havok_pair_filter_result(1);
	}
	if (first_owner->motion_state->slot_6() == 6 || second->motion_state->slot_6() == 6)
	{
		return s_havok_pair_filter_result(1);
	}
	return s_havok_pair_filter_result(0);
}
