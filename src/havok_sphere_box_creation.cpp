// @flags /O2 /GL-
// Creates collision agents that track a single contact between a sphere and a box in either body order.
// The fourth argument supplies the contact owner. Each agent starts without a contact (16-bit index -1).
#include "sphere_box_pair.h"
#include "havok_sphere_box_creation.h"

// @retail 0x2f1b20
c_havok_sphere_box_agent *__cdecl havok_sphere_box_agent_create(long body_a, long body_b, long input, long contact_manager)
{
	return new c_havok_sphere_box_agent(contact_manager);
}

// @retail 0x2f1b50
c_havok_box_sphere_agent *__cdecl havok_box_sphere_agent_create(long body_a, long body_b, long input, long contact_manager)
{
	return new c_havok_box_sphere_agent(contact_manager);
}
