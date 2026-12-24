// @flags /O2 /Gr
// The rigid bodies of a biped's physics component: the many bodies of a ragdoll, or one body for the whole
// character.
#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "globals.h"
#include "havok_components.h"

bool biped_is_grabbing(long unit_index);
long __stdcall havok_component_build_from_model(s_havok_component *component, bool a, bool b, bool c);
void __stdcall havok_component_release_bodies(s_havok_component *component);
void __stdcall havok_component_add_character_body(s_havok_component *component, void *character_physics, byte *physics_state,
 long living_layer, long fallen_layer, bool is_crouched, bool is_fallen);

// Builds the ragdoll of a fallen biped (physics mode 3 at +0x3dc) if its model has a physics model (+0x24)
// and either the ragdoll is active (ragdoll state 1 at +0x34b) or bit 11 of the definition's flags is set.
// Any other biped, and a ragdoll that gets no bodies, has a single body. The collision layer is 9 for a
// living biped, 10 for a fallen one and 11 for one whose ragdoll is at rest (state 2). Bit 23 of the unit's
// flags (+0x134) is the crouch, and a fast lunge can crouch a biped too. The pragma keeps the call below out
// of line to match the original's code.
// @retail 0x1d6b80
void havok_component_build_biped_bodies(s_havok_component *component)
{
	long object_index = component->object_index;
	byte *object = (byte *)havok_object_get(object_index);
	s_biped_definition *definition = (s_biped_definition *)g_tag_instances[*(long *)object & 0xffff].bytes;
	byte *model = g_tag_instances[definition->object.model_tag_index & 0xffff].bytes;
	bool is_crouched;
#pragma inline_depth(0)
	is_crouched = (bool)((*(dword *)(object + 0x134) >> 23) & 1) || biped_is_grabbing(object_index);
#pragma inline_depth()
	byte *state = object + 0x3dc;
	bool is_fallen = *state == 3;
	if (is_fallen && *(long *)(model + 0x24) != NONE &&
		(object[0x34b] == 1 || (bool)((definition->biped.flags >> 11) & 1)))
	{
		component->maximum_body_level = havok_component_build_from_model(component, 0, 0, 1);
		if (!component->rigid_bodies.size)
		{
			havok_component_release_bodies(component);
			havok_component_add_character_body(component, &definition->biped.physics, state, 9, 10, is_crouched, is_fallen);
		}
		else
			component->flags |= 0x40000;
	}
	else
		havok_component_add_character_body(component, &definition->biped.physics, state, 9, 10 + (object[0x34b] == 2), is_crouched, is_fallen);
}
