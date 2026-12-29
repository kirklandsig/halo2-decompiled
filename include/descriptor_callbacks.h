/* A Havok type descriptor built from a callback table alone. No code in this source uses this constructor. */

#ifndef DESCRIPTOR_CALLBACKS_H
#define DESCRIPTOR_CALLBACKS_H

#include "havok_type_descriptor.h"
#include "layout_checks.h"

/* The constructor stores the table in descriptor.callbacks and sets all other descriptor settings to zero. */
struct registered_descriptor
{
	c_havok_type_descriptor descriptor;

	registered_descriptor(descriptor_callback const *operations);
};

CHECK_SIZE(registered_descriptor, 40);

#endif
