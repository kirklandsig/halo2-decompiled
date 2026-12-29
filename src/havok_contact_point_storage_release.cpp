// @flags /O2 /GL-
// The destructor of c_contact_point_storage is defined in contact_array_storage.h.
// It releases 32 bytes per slot in the array's capacity unless the high bit marks borrowed storage.

#include "contact_array_storage.h"

// @retail 0x309930 destructor c_contact_point_storage
