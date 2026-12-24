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

// A fallen biped (mode 3 at +0x3dc) tries a ragdoll if it has a physics model (+0x24) and either
// the ragdoll is active (state 1 at +0x34b) or definition bit 11 is set. If no bodies result,
// it requests a single body on layer 10 even if the ragdoll is at rest.
// @retail 0x1d6b80
void havok_component_build_biped_bodies(s_havok_component *component)
{
	long object_index = component->object_index;
	byte *object = (byte *)havok_object_get(object_index);
	s_biped_definition *definition = (s_biped_definition *)g_tag_instances[*(long *)object & 0xffff].bytes;
	byte *model = g_tag_instances[definition->object.model_tag_index & 0xffff].bytes;
	bool is_crouched;
	// Unit flag bit 23 or a fast melee lunge can select the crouched shape.
	// The pragmas keep the call out of line to match the original's code.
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
		// The usual layers are 9 for living bipeds, 10 for fallen ones and 11 for a resting ragdoll (state 2).
		havok_component_add_character_body(component, &definition->biped.physics, state, 9, 10 + (object[0x34b] == 2), is_crouched, is_fallen);
}
