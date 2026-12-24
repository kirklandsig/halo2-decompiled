// @flags /O2 /Gr
#include "base_definitions.h"
#include "globals.h"
#include "havok_reference.h"
#include "havok_components.h"
#include "havok_bsp_surface_keys.h"
#include "constraint_helpers_314090.h"

struct s_havok_deactivator_allocation
{
	long field_0;
	word allocation_size;
};

// Returns a body deactivator block to the Havok allocator using the size stored in its header.
// @retail 0x1d8dd0
void __cdecl havok_deactivator_free(void *arg_0)
{
	g_havok_memory_allocator->allocate((long)arg_0, ((s_havok_deactivator_allocation *)arg_0)->allocation_size, 0x26);
}

struct s_havok_body_deactivator_slot
{
	byte field_0[0x54];
	c_havok_reference_counted *deactivator;
	void havok_body_set_deactivator(c_havok_reference_counted *arg_0);
};

// Retains the new deactivator, releases the previous one and stores the new reference on the body.
// @retail 0x1d8df0
void s_havok_body_deactivator_slot::havok_body_set_deactivator(c_havok_reference_counted *arg_0)
{
	if (arg_0)
		++arg_0->reference_count;
	if (deactivator)
		havok_reference_remove(deactivator);
	deactivator = arg_0;
}

struct s_havok_body_motion_control : hkRigidBody
{
	void havok_body_set_linear_velocity(hkVector4 const &arg_0);
	void havok_body_apply_point_impulse(hkVector4 const &arg_0, hkVector4 const &arg_1);
};

// Wakes an inactive body in an island before setting its linear velocity.
// @retail 0x1d8e40
void s_havok_body_motion_control::havok_body_set_linear_velocity(hkVector4 const &arg_0)
{
	if (!body_is_simulating().m_bool && m_simulation_island)
		activate();
	m_motion->setLinearVelocity(arg_0);
}

// Wakes an inactive body in an island before applying an impulse at the given point.
// @retail 0x1d8ec0
void s_havok_body_motion_control::havok_body_apply_point_impulse(hkVector4 const &arg_0, hkVector4 const &arg_1)
{
	if (!body_is_simulating().m_bool && m_simulation_island)
		activate();
	m_motion->applyPointImpulse(arg_0, arg_1);
}

class c_havok_object_deactivator : public c_havok_motion_deactivator
{
public:
	long object_index;
	long rigid_body_index;
	c_havok_object_deactivator(hkEntity *arg_0, long arg_1);
	virtual s_havok_sleep_test_result havok_body_can_sleep_strict(void *arg_0);
	virtual s_havok_sleep_test_result havok_body_can_sleep_relaxed(void *arg_0);
	static void operator delete(void *arg_0)
	{
		g_havok_memory_allocator->allocate((long)arg_0, ((c_havok_object_deactivator *)arg_0)->flags, 0x26);
	}
};

// Tests a body against motion limits for its owning object to decide when it can rest.
// @retail 0x1d19d0 deleting c_havok_object_deactivator

// Tests a body against motion limits for its owning object to decide when it can rest.
// @retail 0x1d1820
c_havok_object_deactivator::c_havok_object_deactivator(hkEntity *arg_0, long arg_1)
	: c_havok_motion_deactivator(arg_0), object_index(arg_1)
{
	(void)&arg_1;
	rigid_body_index = havok_entity_property_get(arg_0, 0x2002);
}

struct s_havok_deactivation_object_header
{
 short field_0;
 byte field_2;
 byte object_kind;
 long field_4;
 byte *owner_datum;
};

bool vehicle_has_active_controls(long arg_0);
bool biped_walker_is_airborne(long arg_0);

// Tests whether surface motion, an airborne biped or active vehicle controls should keep a body awake.
// @retail 0x1d1910
char havok_body_has_sleep_override(c_havok_object_deactivator *arg_0)
{
 long local_0 = arg_0->object_index;
 s_havok_deactivation_object_header *local_1 = &((s_havok_deactivation_object_header *)g_object_headers->data)[local_0 & 0xffff];
 byte *local_2 = local_1->owner_datum;
 s_havok_component *local_3 = havok_component_get(*(long *)(local_2 + 0xb4));
 bool local_4 = *((byte *)local_3->rigid_bodies.data + arg_0->rigid_body_index * 0x60 + 0x44) == 1;
 char result = false;
 switch (local_1->object_kind)
 {
 case 0:
  if (local_2[0x34b] == 1) break;
  result = local_4 || biped_walker_is_airborne(local_0);
  break;
 case 1:
  result = local_4 || vehicle_has_active_controls(local_0);
  break;
 default:
  result = local_4;
  break;
 }
 return result;
}

// Checks pose changes against the tighter motion limits unless an override keeps the body awake.
// @retail 0x1d1870
s_havok_sleep_test_result c_havok_object_deactivator::havok_body_can_sleep_strict(void *arg_0)
{
 return havok_body_has_sleep_override(this) ? s_havok_sleep_test_result(false) : c_havok_motion_deactivator::havok_body_can_sleep_strict(arg_0);
}

// Checks pose changes against the looser motion limits unless an override keeps the body awake.
// @retail 0x1d18c0
s_havok_sleep_test_result c_havok_object_deactivator::havok_body_can_sleep_relaxed(void *arg_0)
{
 return havok_body_has_sleep_override(this) ? s_havok_sleep_test_result(false) : c_havok_motion_deactivator::havok_body_can_sleep_relaxed(arg_0);
}
