/* A physics component records contacts with other bodies. */

#ifndef HAVOK_CONTACT_CREATION_H
#define HAVOK_CONTACT_CREATION_H

#include "base_definitions.h"

class c_havok_contact_manager_view;
struct s_havok_material_body;
class hkEntity;
class c_havok_impact_shape_view;

/* Returns the contact index in own_body's component or NONE. */
long __stdcall havok_component_record_contact_and_impact(
	void *listener, bool is_second_body, real mass_scale, c_havok_contact_manager_view *contact_manager,
	short contact_id, s_havok_material_body *own_side, s_havok_material_body *other_side,
	hkEntity *own_body, hkEntity *other_body, c_havok_impact_shape_view **other_shape);

#endif
