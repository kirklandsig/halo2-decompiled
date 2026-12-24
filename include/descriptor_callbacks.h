// Type descriptors of the physics library that are built at start-up from their table of operations alone.

#ifndef DESCRIPTOR_CALLBACKS_H
#define DESCRIPTOR_CALLBACKS_H

#include "havok_type_descriptor.h"

// The constructor passes zero for every type description field except the callback table.
struct registered_descriptor
{
	c_havok_type_descriptor descriptor;

	registered_descriptor(descriptor_callback const *operations);
};

typedef char assert_registered_descriptor_size[sizeof(registered_descriptor) == 40 ? 1 : -1];

#endif
