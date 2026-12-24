#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "globals.h"
#include "havok_components.h"
// @flags /O2 /Gr

bool biped_is_grabbing(long unit_index);
long __stdcall havok_component_build_from_model(s_havok_component *component, bool a, bool b, bool c);
void __stdcall havok_component_release_bodies(s_havok_component *component);
void __stdcall havok_component_add_character_body(s_havok_component *arg_0, void *arg_1, byte *arg_2,
 long arg_3, long arg_4, bool arg_5, bool arg_6);

// Builds the biped ragdoll when eligible and falls back to a single character body.
// @retail 0x1d6b80
void havok_component_build_biped_bodies(s_havok_component *component)
{
	long object_index = component->object_index;
	byte *object = (byte *)havok_object_get(object_index);
	s_biped_definition *definition = (s_biped_definition *)g_tag_instances[*(long *)object & 0xffff].bytes;
	byte *model = g_tag_instances[definition->object.model_tag_index & 0xffff].bytes;
	bool local_4;
#pragma inline_depth(0)
	local_4 = (bool)((*(dword *)(object + 0x134) >> 23) & 1) || biped_is_grabbing(object_index);
#pragma inline_depth()
	byte *state = object + 0x3dc;
	bool local_6 = *state == 3;
	if (local_6 && *(long *)(model + 0x24) != NONE &&
		(object[0x34b] == 1 || (bool)((definition->biped.flags >> 11) & 1)))
	{
		component->maximum_body_level = havok_component_build_from_model(component, 0, 0, 1);
		if (!component->rigid_bodies.size)
		{
			havok_component_release_bodies(component);
			havok_component_add_character_body(component, &definition->biped.physics, state, 9, 10, local_4, local_6);
		}
		else
			component->flags |= 0x40000;
	}
	else
		havok_component_add_character_body(component, &definition->biped.physics, state, 9, 10 + (object[0x34b] == 2), local_4, local_6);
}
