// @flags /O2 /GL-
// The default constraint callbacks ignore entity events. event_1 handles destruction and
// event_2 handles removal from the world. Joints override event_2 to notify their owner.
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
