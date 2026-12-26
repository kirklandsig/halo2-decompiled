// @flags /O2 /Ob1 /arch:SSE /Gr

// Returns a biped to its default physics mode, which follows from its definition and from whether it is dead.
// biped_on_reanimation does the same for one that comes back to life after a ragdoll, a limp body that the physics
// moves. unit_revive has cleared its death flag by then.

#include "unit_record.h"
#include "globals.h"
#include "biped_physics_reset.h"
#include "character_motion_and_contacts.h"
#include "bipeds.h"
#include "unit_actions.h"
#include "biped_death_physics.h"
#include "object_transforms.h"

// Sets the biped's default physics mode. A living biped returns to walking or flight. A dead one becomes
// a fallen body.
// @retail 0xe5930
void biped_restore_default_physics(long object_index)
{
	long mode = biped_get_default_physics_mode(object_index);

	switch (mode)
	{
	case _biped_physics_walking:
		character_physics_set_mode(&((s_biped_record *)OBJECT_DATUM_AT(object_index))->physics_mode,
			_biped_physics_walking);
		break;
	case _biped_physics_flying:
		biped_set_flying_physics(object_index);
		break;
	default:
		biped_set_death_physics(object_index);
		break;
	}
}

// Ends the ragdoll of a revived biped and restores its default physics mode.
// Adds its body back to the physics world if necessary.
// @retail 0xe4bd0
void biped_on_reanimation(long biped_object_index)
{
	s_object_common_datum *biped = OBJECT_DATUM_AT(biped_object_index);

	biped_exit_ragdoll(biped_object_index, true);
	biped_restore_default_physics(biped_object_index);
	if (!TEST_FIELD_BIT(biped->physics_active))
	{
		object_physics_add_to_world(biped_object_index);
	}
}
