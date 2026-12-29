// @flags /O2 /GL-
// The compiler generates this deleting destructor. It destroys the factory and its embedded manager,
// then frees their shared block if the caller requests it.
#include "havok_null_contacts.h"

// @retail 0x30c730 deleting c_havok_null_contact_factory
