// @flags /O2 /GL-
// Creates collision agents that track a single contact between a sphere and a capsule in either body order.
// The fourth argument supplies the contact owner. Each agent starts without a contact (16-bit ID -1).
#include "physlib_referenced_objects.h"

#include "sphere_capsule_pair.h"
#include "physlib_sphere_capsule_creation.h"

// @retail 0x2f00a0
c_physlib_sphere_capsule_agent *__cdecl physlib_sphere_capsule_agent_create(long body_a, long body_b, long input, long contact_manager)
{
	return new c_physlib_sphere_capsule_agent(contact_manager);
}

// @retail 0x2f00d0
c_physlib_capsule_sphere_agent *__cdecl physlib_capsule_sphere_agent_create(long body_a, long body_b, long input, long contact_manager)
{
	return new c_physlib_capsule_sphere_agent(contact_manager);
}
