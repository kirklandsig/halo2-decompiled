/* Recording a collision on the receiving body and linking it to an impact for sounds and effects. */

#ifndef HAVOK_CONTACT_CREATION_H
#define HAVOK_CONTACT_CREATION_H

#include "base_definitions.h"

class c_havok_contact_manager_view;
struct s_havok_material_body;
class hkEntity;
class c_havok_impact_shape_view;

/* Records a contact in own_body's component and links it to a matching or new impact when possible.
   Returns the new contact index, or NONE if the component's outside-world bit is set, tracking is off
   or no slot is available. At 28 contacts a biped makes room by dropping the least upward-facing one.
   The second body sees the reversed normal. A matching impact on the other component prevents a new
   impact without linking this contact to it. The listener and the bits passed through mass_scale are unused. */
long __stdcall havok_component_record_contact_and_impact(
	void *listener, bool is_second_body, real mass_scale, c_havok_contact_manager_view *contact_manager,
	short contact_id, s_havok_material_body *own_side, s_havok_material_body *other_side,
	hkEntity *own_body, hkEntity *other_body, c_havok_impact_shape_view **other_shape);

#endif
