// @flags /O2 /GL- /GX
// Filling a rigid body's description with its default values, and destroying a rigid body together with its
// motion. Havok is a third-party physics library.
#include <new>
#include "havok_body_motion_entity.h"
#include "havok_body_description_and_destruction.h"

enum
{
	_havok_motion_kind_keyframed = 6,
	_havok_motion_kind_fixed = 7
};

struct s_havok_body_description
{
	s_havok_body_description();
};

// The caller supplies storage for the full description. Its constructor in havok_rigid_body_defaults.cpp
// sets unit mass, identity rotation and inertia, and zero velocities.
// @retail 0x3113d0
void __cdecl havok_body_description_initialize(void *memory)
{
	new (memory) s_havok_body_description;
}

// A keyframed (6) or fixed (7) motion can own the dynamic motion it replaced.
// havok_get_saved_dynamic_motion returns that saved motion, if any.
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

// Deletes the body's motion and, before it, the saved one that a keyframed or fixed motion owns.
// @retail 0x311410
c_havok_rigid_body::~c_havok_rigid_body()
{
	c_havok_body_motion_type *active_motion = active_motion_object;
	if (active_motion_object->type() == _havok_motion_kind_keyframed)
	{
		c_havok_saved_motion *saved_motion = (c_havok_saved_motion *)((s_havok_saved_motion_slot *)active_motion)->havok_get_saved_dynamic_motion();
		delete saved_motion;
	}
	if (active_motion_object->type() == _havok_motion_kind_fixed)
	{
		c_havok_saved_motion *saved_motion = (c_havok_saved_motion *)((s_havok_saved_motion_slot *)active_motion)->havok_get_saved_dynamic_motion();
		delete saved_motion;
	}
	delete active_motion;
}
