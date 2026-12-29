// @flags /O2 /GL-
// The constructor of the empty deactivator description. A deactivator decides when a resting body can sleep.
// Its description holds its saved settings. The shared deactivator keeps bodies awake and needs no settings.
// Its empty description serves as the base for other deactivator descriptions.

#include "physlib_default_construction.h"
#include "physlib_deactivator_description.h"

// Initializes the empty base of deactivator descriptions without modifying any fields.
// @retail 0x31bc60
s_physlib_shared_deactivator_description::s_physlib_shared_deactivator_description()
{
	physlib_noop_constructor(this);
}
