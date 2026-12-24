// @flags /O2 /GL-
// The deleting destructor releases the null contact factory and its embedded manager in one block.
#include "havok_null_contacts.h"

// @retail 0x30c730 deleting c_havok_null_contact_factory
