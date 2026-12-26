// @flags /O2 /GL-

#include "havok_default_construction.h"
#include "havok_deactivator_description.h"

// Initializes the empty base of deactivator descriptions without modifying any fields.
// @retail 0x31bc60
s_havok_shared_deactivator_description::s_havok_shared_deactivator_description()
{
	havok_noop_constructor(this);
}
