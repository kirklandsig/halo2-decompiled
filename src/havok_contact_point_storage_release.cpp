// @flags /O2 /GL-
// The contact point array releases its storage in units of 32 bytes per point.
// A set high bit in the capacity marks storage owned elsewhere.

#include "contact_array_storage.h"

// @retail 0x309930 destructor c_contact_point_storage
