// @flags /O2 /Gr
// When the rigid bodies of game objects may come to rest. The deactivator here adds the game's own reasons
// to stay awake to Havok's motion tests. The file also sets a body's deactivator, its linear velocity and an
// impulse at a point. Havok is a third-party physics library.
#include "base_definitions.h"
#include "globals.h"
#include "havok_reference.h"
#include "havok_components.h"
#include "havok_bsp_surface_keys.h"
#include "havok_joint_types.h"

struct s_havok_deactivator_allocation
{
	long field_0;
	word allocation_size;
};

// Gives a deactivator's block back to Havok's allocator with the size stored in its header and the tag 0x26.
// The slot that is named allocate releases a block in this allocator.
// @retail 0x1d8dd0
void __cdecl havok_deactivator_free(void *block)
{
	g_havok_memory_allocator->allocate((long)block, ((s_havok_deactivator_allocation *)block)->allocation_size, 0x26);
}

struct s_havok_body_deactivator_slot
{
	byte field_0[0x54];
	c_havok_reference_counted *deactivator;
	void havok_body_set_deactivator(c_havok_reference_counted *new_deactivator);
};

// Retains the new deactivator, releases the previous one and stores the new reference on the body.
// @retail 0x1d8df0
void s_havok_body_deactivator_slot::havok_body_set_deactivator(c_havok_reference_counted *new_deactivator)
{
	if (new_deactivator)
		++new_deactivator->reference_count;
	if (deactivator)
		havok_reference_remove(deactivator);
	deactivator = new_deactivator;
}

struct s_havok_body_motion_control : hkRigidBody
{
	void havok_body_set_linear_velocity(hkVector4 const &velocity);
	void havok_body_apply_point_impulse(hkVector4 const &impulse, hkVector4 const &point);
};

// Sets the linear velocity. A body asleep in an island is woken first.
// @retail 0x1d8e40
void s_havok_body_motion_control::havok_body_set_linear_velocity(hkVector4 const &velocity)
{
	if (!body_is_simulating().m_bool && m_simulation_island)
		activate();
	m_motion->setLinearVelocity(velocity);
}

// Applies an impulse at a point. A body asleep in an island is woken first.
// @retail 0x1d8ec0
void s_havok_body_motion_control::havok_body_apply_point_impulse(hkVector4 const &impulse, hkVector4 const &point)
{
	if (!body_is_simulating().m_bool && m_simulation_island)
		activate();
	m_motion->applyPointImpulse(impulse, point);
}

// The deactivator of a rigid body that belongs to a game object. rigid_body_index is the body's place among
// the rigid bodies of the object's component.
class c_havok_object_deactivator : public c_havok_motion_deactivator
{
public:
	long object_index;
	long rigid_body_index;
	c_havok_object_deactivator(hkEntity *entity, long owner_object_index);
	virtual s_havok_sleep_test_result havok_body_can_sleep_strict(void *body);
	virtual s_havok_sleep_test_result havok_body_can_sleep_relaxed(void *body);
	static void operator delete(void *block)
	{
		g_havok_memory_allocator->allocate((long)block, ((c_havok_object_deactivator *)block)->flags, 0x26);
	}
};

// @retail 0x1d19d0 deleting c_havok_object_deactivator

// The game stores the body's index in the entity's property 0x2002.
// @retail 0x1d1820
c_havok_object_deactivator::c_havok_object_deactivator(hkEntity *entity, long owner_object_index)
	: c_havok_motion_deactivator(entity), object_index(owner_object_index)
{
	// Written this way to match the original's code.
	(void)&owner_object_index;
	rigid_body_index = havok_entity_property_get(entity, 0x2002);
}

struct s_havok_deactivation_object_header
{
 short field_0;
 byte field_2;
 byte object_kind;
 long field_4;
 byte *owner_datum;
};

bool vehicle_has_active_controls(long vehicle_index);
bool biped_walker_is_airborne(long object_index);

// Tells whether the game keeps the body awake whatever its motion: when it rests on a surface that moves
// things along (surface_velocity_mode 1, the byte at 0x44), when a walking biped is airborne, or when a
// vehicle's controls are in use. A biped in ragdoll state 1 (the byte at 0x34b) is never kept awake here.
// @retail 0x1d1910
char havok_body_has_sleep_override(c_havok_object_deactivator *deactivator)
{
 long owner_object_index = deactivator->object_index;
 s_havok_deactivation_object_header *object_header = &((s_havok_deactivation_object_header *)g_object_headers->data)[owner_object_index & 0xffff];
 byte *object = object_header->owner_datum;
 s_havok_component *component = havok_component_get(*(long *)(object + 0xb4));
 bool on_moving_surface = *((byte *)component->rigid_bodies.data + deactivator->rigid_body_index * 0x60 + 0x44) == 1;
 char result = false;
 switch (object_header->object_kind)
 {
 case 0: // biped
  if (object[0x34b] == 1) break;
  result = on_moving_surface || biped_walker_is_airborne(owner_object_index);
  break;
 case 1: // vehicle
  result = on_moving_surface || vehicle_has_active_controls(owner_object_index);
  break;
 default:
  result = on_moving_surface;
  break;
 }
 return result;
}

// Checks pose changes against the tighter motion limits unless an override keeps the body awake.
// @retail 0x1d1870
s_havok_sleep_test_result c_havok_object_deactivator::havok_body_can_sleep_strict(void *body)
{
 return havok_body_has_sleep_override(this) ? s_havok_sleep_test_result(false) : c_havok_motion_deactivator::havok_body_can_sleep_strict(body);
}

// Checks pose changes against the looser motion limits unless an override keeps the body awake.
// @retail 0x1d18c0
s_havok_sleep_test_result c_havok_object_deactivator::havok_body_can_sleep_relaxed(void *body)
{
 return havok_body_has_sleep_override(this) ? s_havok_sleep_test_result(false) : c_havok_motion_deactivator::havok_body_can_sleep_relaxed(body);
}
