// @flags /O2 /GL-
// The default constraint callbacks ignore entity events. Constraints can override individual callbacks.
#include "havok_entity_listeners.h"

void s_havok_constraint_interface::event_1(hkEntity *)
{
}

void s_havok_constraint_interface::event_2(hkEntity *)
{
}

void s_havok_constraint_interface::event_3(hkEntity *)
{
}

// @retail 0x31b9b0 destructor s_havok_constraint_interface

// @retail 0x31b9c0 deleting s_havok_constraint_interface
