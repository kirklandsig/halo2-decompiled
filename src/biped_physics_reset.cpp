// @flags /O2 /Ob1 /arch:SSE /Gr
/* BIPED_PHYSICS_RESET.CPP: the biped's return to its default physics mode and the
   wake-up that uses it; retail calls both out of line at every site, so they
   build in their own /Ob1 file. biped_restore_default_physics is BirchWoodGod's decompilation, moved
   here from biped_airborne_and_motion.cpp with its body unchanged. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"

struct s_biped_movement_header
{
	byte unknown00[8];
	byte *biped;
};

#define E57E0_BIPED_GET(index) (((s_biped_movement_header *)g_object_headers->data)[(index) & 0xffff].biped)

void character_physics_set_mode(void *state, long mode);
long biped_get_default_physics_mode(long object_index);
void biped_set_flying_physics(long object_index);
void biped_set_death_physics(long object_index);

/* returns the biped to its default physics mode */
// @retail 0xe5930
void biped_restore_default_physics(long object_index)
{
	long mode = biped_get_default_physics_mode(object_index);

	switch (mode)
	{
	case 1:
		character_physics_set_mode(E57E0_BIPED_GET(object_index) + 0x3dc, 1);
		break;
	case 2:
		biped_set_flying_physics(object_index);
		break;
	default:
		biped_set_death_physics(object_index);
		break;
	}
}

void __stdcall biped_exit_ragdoll(long biped_object_index, bool flag);
void __stdcall object_physics_add_to_world(long unit_index);

// Ends the ragdoll, restores normal movement and adds the body back to the physics world if needed.
// @retail 0xe4bd0
void biped_on_reanimation(long biped_object_index)
{
	byte *biped = E57E0_BIPED_GET(biped_object_index);

	biped_exit_ragdoll(biped_object_index, true);
	biped_restore_default_physics(biped_object_index);
	if (!TEST_FIELD_BIT((*(word *)(biped + 0xc0) >> 6) & 1))
	{
		object_physics_add_to_world(biped_object_index);
	}
}
