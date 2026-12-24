#include "unknown_11c920.h"
#include "object_tag_definitions.h"
#include "globals.h"
#include "unknown_1cec30.h"
// @flags /O2 /Gr

bool function_e0dc0(long unit_index);
long __stdcall function_1d5940(s_havok_component *component, bool a, bool b, bool c);
void __stdcall function_1d01c0(s_havok_component *component);
void __stdcall function_1d6d00(s_havok_component *arg_0, void *arg_1, byte *arg_2,
 long arg_3, long arg_4, bool arg_5, bool arg_6);

// @retail 0x1d6b80
void function_1d6b80(s_havok_component *component)
{
	long object_index = component->object_index;
	byte *object = (byte *)havok_object_get(object_index);
	s_biped_definition *definition = (s_biped_definition *)g_4e3b44[*(long *)object & 0xffff].bytes;
	byte *model = g_4e3b44[definition->object.model_tag_index & 0xffff].bytes;
	bool local_4;
#pragma inline_depth(0)
	local_4 = (bool)((*(dword *)(object + 0x134) >> 23) & 1) || function_e0dc0(object_index);
#pragma inline_depth()
	byte *state = object + 0x3dc;
	bool local_6 = *state == 3;
	if (local_6 && *(long *)(model + 0x24) != NONE &&
		(object[0x34b] == 1 || (bool)((definition->biped.flags >> 11) & 1)))
	{
		component->unknown1c = function_1d5940(component, 0, 0, 1);
		if (!component->rigid_bodies.size)
		{
			function_1d01c0(component);
			function_1d6d00(component, &definition->biped.physics, state, 9, 10, local_4, local_6);
		}
		else
			component->unknown04 |= 0x40000;
	}
	else
		function_1d6d00(component, &definition->biped.physics, state, 9, 10 + (object[0x34b] == 2), local_4, local_6);
}
