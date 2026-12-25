// @flags /O2 /GL-

#include "havok_default_construction.h"

// Returns the object it is given and changes nothing. s_havok_shared_deactivator_description's constructor and game
// code call it.
// @retail 0x31bc70
void *__fastcall havok_noop_constructor(void *object)
{
	return object;
}
