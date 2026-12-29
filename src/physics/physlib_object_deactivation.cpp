// When an object becomes inactive, it can leave ragdoll mode or rebuild its physics component.
#include "object_kinds.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "unit_record.h"
#include "physlib_components.h"
#include "physlib_object_deactivation.h"
#include "bipeds.h"
#include "game_physlib_world.h"

// @flags /O2 /Ob1 /arch:SSE /Gr

// End ragdoll mode when needed and rebuild any physics component last built while the object was active.
// A biped first leaves ragdoll mode if its ragdoll is active and it uses fallen physics. The false argument
// tells biped_exit_ragdoll not to look for a clear spot. biped_exit_ragdoll also rebuilds the component in
// the same slot, and that refreshes the active-at-build bit.
// The game rebuilds the bodies again only if the bit is still set.
// @retail 0x1c38a0
void __stdcall physlib_object_on_deactivation(long object_index)
{
	// Read through the parameter's address to match the original's code.
	long const *index_address = &object_index;
	long slot = *index_address & k_record_pool_index_mask;
	s_object_common_datum *object = ((s_object_header_datum *)g_object_headers->data)[slot].object;
	s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[slot];
	if ((1 << header->type) & k_object_biped_flag)
	{
		s_biped_record *biped = (s_biped_record *)((s_object_header_datum *)g_object_headers->data)[slot].object;
		if (biped->ragdoll_mode == _ragdoll_active && biped->physics_mode == _biped_physics_fallen)
			biped_exit_ragdoll(*index_address, false);
	}
	long component_index = object->physlib_component_index;
	if (component_index != NONE &&
		(bool)((physlib_component_get(component_index)->flags >> k_physlib_component_was_active_at_build_bit) & 1))
		physlib_object_rebuild_component(*index_address, 0); // The rebuild starts with all component flags clear.
}
