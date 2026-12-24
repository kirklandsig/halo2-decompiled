#include "base_definitions.h"
#include "havok_components.h"
// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_havok_deactivation_header
{
 word field_0;
 byte field_2;
 byte object_type;
 dword field_4;
 byte *instance;
};
void __stdcall biped_exit_ragdoll(long arg_0, bool arg_1);
void __stdcall havok_object_rebuild_component(long arg_0, dword arg_1);

// Takes eligible bipeds out of ragdoll and rebuilds flagged components when the object becomes inactive.
// @retail 0x1c38a0
void __stdcall havok_object_on_deactivation(long arg_0)
{
 long const *local_5 = &arg_0;
 long local_6 = *local_5 & 0xffff;
 byte *local_2 = ((s_havok_deactivation_header *)g_object_headers->data)[local_6].instance;
 s_havok_deactivation_header *local_1 = &((s_havok_deactivation_header *)g_object_headers->data)[local_6];
 if ((1 << local_1->object_type) & 1)
 {
  byte *local_3 = ((s_havok_deactivation_header *)g_object_headers->data)[local_6].instance;
  if (local_3[0x34b] == 1 && local_3[0x3dc] == 3)
   biped_exit_ragdoll(*local_5, 0);
 }
 long local_4 = *(long *)(local_2 + 0xb4);
 if (local_4 != NONE && (bool)((havok_component_get(local_4)->flags >> 17) & 1))
  havok_object_rebuild_component(*local_5, 0);
}
