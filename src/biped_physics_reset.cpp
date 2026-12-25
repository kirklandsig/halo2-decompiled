// @flags /O2 /Ob1 /arch:SSE /Gr
/* Returns a biped to its default physics mode, also after it has been a ragdoll.
   biped_restore_default_physics is BirchWoodGod's decompilation. */

#include "base_definitions.h"
#include "object_datum.h"
#include "real_math_types.h"
#include "globals.h"
#include "biped_physics_reset.h"
#include "character_motion_and_contacts.h"
#include "bipeds.h"
#include "unit_actions.h"
#include "biped_death_physics.h"
#include "object_transforms.h"

struct s_biped_movement_header
{
	byte unknown00[8];
	byte *biped;
};

#define E57E0_BIPED_GET(index) (((s_biped_movement_header *)g_object_headers->data)[(index) & 0xffff].biped)

/* The default is walking (1), flying (2) or, for a dead biped, the physics of a fallen body. */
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

// Ends the ragdoll of a biped that is brought back to life and restores its movement. Bit 6 of the word at
// +0xc0 tells whether its body is in the physics world; if not, the body is added.
// @retail 0xe4bd0
void biped_on_reanimation(long biped_object_index)
{
	s_object_common_datum *biped = (s_object_common_datum *)E57E0_BIPED_GET(biped_object_index);

	biped_exit_ragdoll(biped_object_index, true);
	biped_restore_default_physics(biped_object_index);
	if (!TEST_FIELD_BIT((biped->rigid_body_flags >> 6) & 1))
	{
		object_physics_add_to_world(biped_object_index);
	}
}
