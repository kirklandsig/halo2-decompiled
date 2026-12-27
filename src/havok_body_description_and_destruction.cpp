// @flags /O2 /GL- /GX
// Filling a rigid body's description with its default values, and destroying a rigid body together with its
// motion. Havok is a third-party physics library.
#include "havok_motion_kinds.h"
#include "havok_world_body_access.h"
#include <new>
#include "havok_body_motion_entity.h"
#include "havok_motion_description.h"
#include "havok_body_description_and_destruction.h"

// Constructs a default rigid body description in the supplied storage.
// Its constructor in havok_rigid_body_defaults.cpp sets unit mass, identity rotation and inertia, and zero velocities.
// @retail 0x3113d0
void __cdecl havok_body_description_initialize(void *memory)
{
	new (memory) s_havok_body_description;
}

// This view lets the destructor identify the current motion kind. The unused methods omit their
// arguments and results because they only hold places in the virtual table.
// c_motion_dispatch in havok_motion_base.h gives their full signatures.
// A keyframed motion (6) follows prescribed velocities. A fixed motion (7) stays in place.
// Either can own the dynamic motion it replaces, which responds to forces.
// havok_get_saved_dynamic_motion returns that saved motion, if any.
class c_havok_body_motion_type
{
public:
	virtual ~c_havok_body_motion_type() {}
	virtual void integrate() {}
	virtual void apply_accumulated() {}
	virtual void write_state() {}
	virtual void read_state() {}
	virtual void output_size() {}
	virtual long type() { return 0; }
};

class c_havok_saved_motion
{
public:
	virtual ~c_havok_saved_motion() {}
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
