// When an object becomes inactive, it can leave ragdoll mode or rebuild its physics component.
#include "object_kinds.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "havok_components.h"
#include "havok_object_deactivation.h"
#include "bipeds.h"
#include "game_havok_world.h"

// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_havok_deactivation_header
{
 word field_0;
 byte field_2;
 byte object_type;
 dword field_4;
 byte *instance;
};

// A fallen biped in physics mode 3 leaves ragdoll mode without a placement request.
// Exiting ragdoll can replace the component, so the object reads its component index afterwards.
// If bit 17 is set on the current component, the game rebuilds it.
// @retail 0x1c38a0
void __stdcall havok_object_on_deactivation(long object_index)
{
 long const *index_address = &object_index;
 long slot = *index_address & 0xffff;
 s_object_common_datum *object = (s_object_common_datum *)((s_havok_deactivation_header *)g_object_headers->data)[slot].instance;
 s_havok_deactivation_header *header = &((s_havok_deactivation_header *)g_object_headers->data)[slot];
 if ((1 << header->object_type) & k_object_biped_flag)
 {
  byte *biped = ((s_havok_deactivation_header *)g_object_headers->data)[slot].instance;
  if (biped[0x34b] == 1 && biped[0x3dc] == 3)
   biped_exit_ragdoll(*index_address, 0);
 }
 long component_index = object->havok_component_index;
 if (component_index != NONE && (bool)((havok_component_get(component_index)->flags >> 17) & 1))
  havok_object_rebuild_component(*index_address, 0);
}
