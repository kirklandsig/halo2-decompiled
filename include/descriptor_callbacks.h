#ifndef DESCRIPTOR_CALLBACKS_H
#define DESCRIPTOR_CALLBACKS_H

#include "eight_values_2d96c0.h"

// These startup registrations supply the operations of a retail descriptor.
struct registered_descriptor
{
	c_havok_type_descriptor descriptor;

	registered_descriptor(descriptor_callback const *operations);
};

typedef char assert_registered_descriptor_size[sizeof(registered_descriptor) == 40 ? 1 : -1];

#endif
