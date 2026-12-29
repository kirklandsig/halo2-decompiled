/* Recording a collision on the receiving body and linking it to an impact for sounds and effects. */

#ifndef PHYSLIB_CONTACT_CREATION_H
#define PHYSLIB_CONTACT_CREATION_H

#include "base_definitions.h"

class c_physlib_contact_manager_view;
struct s_physlib_material_body;
class c_physlib_entity_view;
class c_physlib_impact_shape_view;

/* Records a contact in own_body's component and links it to a matching or new impact when possible.
   Returns the new contact index, or NONE if the component's outside-world bit is set, tracking is off
   or no slot is available. At 28 contacts a biped makes room by dropping the least upward-facing one.
   The second body sees the reversed normal. A matching impact on the other component prevents a new
   impact without linking this contact to it. The listener and the bits passed through mass_scale are unused. */
long __stdcall physlib_component_record_contact_and_impact(
	void *listener, bool is_second_body, real mass_scale, c_physlib_contact_manager_view *contact_manager,
	short contact_id, s_physlib_material_body *own_side, s_physlib_material_body *other_side,
	c_physlib_entity_view *own_body, c_physlib_entity_view *other_body, c_physlib_impact_shape_view **other_shape);

#endif
