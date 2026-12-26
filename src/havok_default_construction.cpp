// @flags /O2 /GL-

#include "havok_default_construction.h"

// Returns the object pointer without writing to the object.
// The deactivator and pair settings constructors share this empty initialization step.
// The tree overlap query also calls it on the bounds before computing them.
// @retail 0x31bc70
void *__fastcall havok_noop_constructor(void *object)
{
	return object;
}
