// @flags /O2 /GL-

#include "physlib_default_construction.h"

// Returns the object pointer without writing to the object.
// The deactivator description and default pair settings constructors call this function.
// Some temporary arrays use it as their element constructor.
// The tree overlap query also calls it on the bounds before computing them.
// @retail 0x31bc70
void *__fastcall physlib_noop_constructor(void *object)
{
	return object;
}
