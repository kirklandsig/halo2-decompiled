/* Recording a collision on the receiving body and linking it to an impact for sounds and effects. */

#ifndef HAVOK_CONTACT_CREATION_H
#define HAVOK_CONTACT_CREATION_H

#include "base_definitions.h"

class c_havok_contact_manager_view;
struct s_havok_material_body;
class hkEntity;
class c_havok_impact_shape_view;

/* Returns the new contact index or NONE if the component's outside-world bit is set, tracking is off
   or no slot is available. The second body sees the reversed normal. A contact can survive without an impact.
   The listener and the bits passed through mass_scale do not affect the result. */
long __stdcall havok_component_record_contact_and_impact(
	void *listener, bool is_second_body, real mass_scale, c_havok_contact_manager_view *contact_manager,
	short contact_id, s_havok_material_body *own_side, s_havok_material_body *other_side,
	hkEntity *own_body, hkEntity *other_body, c_havok_impact_shape_view **other_shape);

#endif
