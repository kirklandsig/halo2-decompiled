// @flags /O2 /GL-
// The default constraint callbacks ignore entity events. Joints override on_entity_removed to ask the island
// that owns them to remove them. Nothing here calls or overrides unknown_entity_callback, so its purpose is open.
#include "havok_entity_listeners.h"

void s_havok_constraint_interface::on_entity_destroyed(hkEntity *)
{
}

void s_havok_constraint_interface::on_entity_removed(hkEntity *)
{
}

void s_havok_constraint_interface::unknown_entity_callback(hkEntity *)
{
}

// @retail 0x31b9b0 destructor s_havok_constraint_interface

// @retail 0x31b9c0 deleting s_havok_constraint_interface
