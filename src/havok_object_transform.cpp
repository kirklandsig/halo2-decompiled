// Object placement changes can move the rigid bodies in the object's physics component.
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
// @flags /O2 /Gr

void __stdcall havok_component_reposition_bodies(long component_index, s_havok_component *component);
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

// The caller sets position_unchanged only when no position is supplied. A rejected move leaves it false.
// An update on demand still respects the placement block and skips rotation-only changes for components
// that ignore rotation. The repeated test for blocked matches the original code.
// @retail 0x1c4a80
void havok_object_sync_body_placement(long object_index, bool position_unchanged, bool force)
{
 long index = havok_object_get(object_index)->havok_component_index;
 if (index != NONE)
 {
  s_havok_transform_flags *flags = &((s_havok_transform_flags *)g_havok_components->data)[index & 0xffff];
  if (!(bool)flags->ignores_rotation || !(byte)position_unchanged)
  {
   bool blocked = (bool)flags->blocks_placement_sync;
   if (!blocked && !(bool)flags->requires_forced_sync || (byte)force && !blocked)
    havok_component_reposition_bodies(index, (s_havok_component *)flags);
  }
 }
}
