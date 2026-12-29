// @flags /O2 /GL-
// Taking a listener for activation and deactivation off a rigid body.
#include "physlib_constraint_entities.h"

// Clears the listener's slot and leaves the length of the list as it is. For a listener that is not in the
// list the original writes the zero into the word before the list.
// @retail 0x30bd10
void c_physlib_body_activation_removal_view::physlib_body_remove_activation_listener(void *listener)
{
	listeners[find(listener)] = 0;
}
