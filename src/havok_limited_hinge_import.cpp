// @flags /O2 /Ob1 /GL-
// These callbacks restore ordinary and limited hinges from saved joint descriptions.
#include "havok_constraint_types.h"
#include "havok_limited_hinge_import.h"

// Import resets the previous angle to zero. The solver uses it to detect crossings of plus or minus pi.
// @retail 0x3137f0
void c_havok_limited_hinge::import_description(s_havok_limited_hinge_description const *d)
{
	import_base(d);
	import_fields(d);
}

// @retail 0x313300
void __cdecl havok_import_limited_hinge(c_havok_limited_hinge *object, s_havok_limited_hinge_description const *d)
{
	object->import_description(d);
}

// @retail 0x313b10
void __cdecl havok_import_hinge(c_havok_hinge *object, s_havok_hinge_description const *d)
{
	object->import_description(d);
}
