// @flags /O2 /GL-
// Havok (third-party physics library): copying the description of a capsule out. It is one of the callbacks
// in g_havok_capsule_callback_table.

#include "havok_capsule_type_get_description.h"

struct s_havok_capsule_values;

class c_havok_capsule_source_view
{
public:
	void havok_capsule_get_description(s_havok_capsule_values *description) const;
};

// Copies the user value, the radius and both end points of a capsule into a description.
// @retail 0x2df2f0
void __cdecl havok_capsule_type_get_description(c_havok_capsule_source_view const *capsule, s_havok_capsule_values *description)
{
	capsule->havok_capsule_get_description(description);
}
