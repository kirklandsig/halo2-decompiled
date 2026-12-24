// @flags /O2 /GL-
// The collision dispatcher releases the registration array when it owns the storage.
// The enclosing dispatcher owns the list itself.

#include "havok_agent_table.h"
// @retail 0x2e5fa0 destructor s_havok_agent_registration_list
