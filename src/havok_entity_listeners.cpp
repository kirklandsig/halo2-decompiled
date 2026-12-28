// @flags /O2 /GL-
// These are the default callbacks of a constraint. They ignore the events of its bodies.
// c_havok_constraint overrides on_entity_removed to ask the island that owns it, a group of bodies solved
// together, to remove it. Contacts go back to the default and ignore the event.
// Nothing here calls or overrides unknown_entity_callback, so its purpose is open.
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
