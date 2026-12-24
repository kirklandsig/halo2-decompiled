// @flags /O2 /GL- /GX
// Havok (third-party physics library): an entity set to a kind keeps it when
// it already has that kind; kind 1 takes the shared object of that kind, and
// kind 2 a new object (0x314710) built for the entity.
#include "havok_reference.h"
#include "havok_shared_deactivator.h"
#include "havok_referenced_objects.h"
#include "havok_joint_types.h"

c_havok_shared_deactivator g_havok_shared_deactivator;

class hkEntity;

// the object an entity keeps for its kind, with the query of that kind
class c_havok_deactivator_type : public c_havok_reference_counted
{
public:
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual long kind() { return 0; }
};

// the entity as the game's havok_body_set_deactivator sees it: it takes a reference to the new
// object and drops the old one
struct s_havok_body_deactivator_slot
{
	byte field_0[0x54];
	c_havok_reference_counted *deactivator;
	void havok_body_set_deactivator(c_havok_reference_counted *arg_0);
};

class c_havok_entity_deactivator_view : public s_havok_body_deactivator_slot
{
public:
	void update(long value);
};

// @retail 0x311690
void c_havok_entity_deactivator_view::update(long value)
{
	c_havok_deactivator_type *kind = (c_havok_deactivator_type *)deactivator;
	if (kind && kind->kind() == value)
	{
		return;
	}
	switch (value)
	{
	case 1:
		g_havok_shared_deactivator.reference_count++;
		if (deactivator)
		{
			havok_reference_remove(deactivator);
		}
		deactivator = (c_havok_reference_counted *)&g_havok_shared_deactivator;
		break;
	case 2:
		{
			c_havok_motion_deactivator *object = new c_havok_motion_deactivator((hkEntity *)this);
			havok_body_set_deactivator((c_havok_reference_counted *)object);
			havok_reference_remove((c_havok_reference_counted *)object);
		}
		break;
	}
}
