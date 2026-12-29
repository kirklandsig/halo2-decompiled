// @flags /O2 /GL-
// The null contact factory destroys its embedded manager before its reference-counted base.
#include "physlib_null_contacts.h"

// @retail 0x30c760 destructor c_physlib_null_contact_factory
