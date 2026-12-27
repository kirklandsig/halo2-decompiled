// @flags /O2 /Gr
// Tells whether a walking biped is in the air, which keeps its physics body from going to sleep.

#include "base_definitions.h"
#include "globals.h"
#include "biped_airborne_walker.h"
#include "biped_airborne.h"
#include "unit_record.h"

// Tests whether the biped is in walking physics mode and airborne. biped_is_airborne alone also accepts
// fallen bodies (_biped_physics_ragdoll).
// @retail 0xe5240
bool biped_walker_is_airborne(long object_index)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(object_index);
	bool result = false;

	if (biped->physics_mode == _biped_physics_walking)
		result = biped_is_airborne(object_index);
	return result;
}
