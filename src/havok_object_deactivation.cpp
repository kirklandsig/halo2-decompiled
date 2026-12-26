// When an object becomes inactive, it can leave ragdoll mode or rebuild its physics component.
#include "object_kinds.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "unit_record.h"
#include "havok_components.h"
#include "havok_object_deactivation.h"
#include "bipeds.h"
#include "game_havok_world.h"

// @flags /O2 /Ob1 /arch:SSE /Gr

enum
{
	_biped_ragdoll_active = 1
};

#define k_datum_index_mask 0xffff
#define k_havok_component_was_active_at_build_bit 17

struct s_havok_deactivation_header
{
	word field_0;
	byte field_2;
	byte object_type;
	dword field_4;
	byte *instance;
};

// A fallen biped in an active ragdoll leaves ragdoll mode without a placement request.
// Exiting ragdoll can replace the component, so the object reads its component index afterwards.
// If the component was built while the object was active, the game rebuilds it.
// @retail 0x1c38a0
void __stdcall havok_object_on_deactivation(long object_index)
{
	// Read through the parameter's address to match the original's code.
	long const *index_address = &object_index;
	long slot = *index_address & k_datum_index_mask;
	s_object_common_datum *object = (s_object_common_datum *)((s_havok_deactivation_header *)g_object_headers->data)[slot].instance;
	s_havok_deactivation_header *header = &((s_havok_deactivation_header *)g_object_headers->data)[slot];
	if ((1 << header->object_type) & k_object_biped_flag)
	{
		s_biped_record *biped = (s_biped_record *)((s_havok_deactivation_header *)g_object_headers->data)[slot].instance;
		if (biped->ragdoll_mode == _biped_ragdoll_active && biped->physics_mode == _biped_physics_ragdoll)
			biped_exit_ragdoll(*index_address, false);
	}
	long component_index = object->havok_component_index;
	if (component_index != NONE && (bool)((havok_component_get(component_index)->flags >> k_havok_component_was_active_at_build_bit) & 1))
		havok_object_rebuild_component(*index_address, 0);
}
