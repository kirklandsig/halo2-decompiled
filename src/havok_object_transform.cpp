#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
// @flags /O2 /Gr

void __stdcall havok_component_reposition_bodies(long arg_0, s_havok_component *arg_1);
struct s_havok_transform_flags
{
 long field_0;
 union
 {
  dword field_4;
  struct
  {
   dword field_400 : 1;
   dword ignores_rotation : 1;
   dword field_402 : 5;
   dword requires_forced_sync : 1;
   dword blocks_placement_sync : 1;
   dword field_409 : 23;
  };
 };
 byte field_8[0xa0 - 8];
};

// Updates body transforms after an object moves if the component flags and the caller's option allow it.
// @retail 0x1c4a80
void havok_object_sync_body_placement(long arg_0, bool arg_1, bool arg_2)
{
 long local_0 = havok_object_get(arg_0)->havok_component_index;
 if (local_0 != NONE)
 {
  s_havok_transform_flags *local_1 = &((s_havok_transform_flags *)g_havok_components->data)[local_0 & 0xffff];
  if (!(bool)local_1->ignores_rotation || !(byte)arg_1)
  {
   bool local_2 = (bool)local_1->blocks_placement_sync;
   if (!local_2 && !(bool)local_1->requires_forced_sync || (byte)arg_2 && !local_2)
    havok_component_reposition_bodies(local_0, (s_havok_component *)local_1);
  }
 }
}
