// @flags /O2 /GL- /GX
// Havok (third-party physics library): constructs a description in place, in
// the memory it is given.
#include <new>
#include "havok_body_motion_entity.h"

struct s_havok_body_description
{
	s_havok_body_description();
};

// Constructs a default rigid body description in the supplied storage.
// @retail 0x3113d0
void __cdecl havok_body_description_initialize(void *memory)
{
	new (memory) s_havok_body_description;
}

// the object held at 0x3c: types 6 and 7 own a further object, which the
// accessor havok_get_saved_dynamic_motion returns
class c_havok_body_motion_type
{
public:
	virtual ~c_havok_body_motion_type() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual long type() { return 0; }
};

class c_havok_saved_motion
{
public:
	virtual ~c_havok_saved_motion() {}
};

struct s_havok_saved_motion_slot
{
	char unknown0[0xc0];
	long field_c0;

	long havok_get_saved_dynamic_motion() const;
};

// deletes the held object, and first, for types 6 and 7, the object it owns
// @retail 0x311410
c_havok_rigid_body::~c_havok_rigid_body()
{
	c_havok_body_motion_type *held = active_motion_object;
	if (active_motion_object->type() == 6)
	{
		c_havok_saved_motion *owned = (c_havok_saved_motion *)((s_havok_saved_motion_slot *)held)->havok_get_saved_dynamic_motion();
		delete owned;
	}
	if (active_motion_object->type() == 7)
	{
		c_havok_saved_motion *owned = (c_havok_saved_motion *)((s_havok_saved_motion_slot *)held)->havok_get_saved_dynamic_motion();
		delete owned;
	}
	delete held;
}
