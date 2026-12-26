/* Havok can describe a physics type at startup with just its table of callbacks. */

#ifndef DESCRIPTOR_CALLBACKS_H
#define DESCRIPTOR_CALLBACKS_H

#include "havok_type_descriptor.h"
#include "layout_checks.h"

/* The registration holds a descriptor with no name, parent or declared members. */
struct registered_descriptor
{
	c_havok_type_descriptor descriptor;

	registered_descriptor(descriptor_callback const *operations);
};

CHECK_SIZE(registered_descriptor, 40);

#endif
