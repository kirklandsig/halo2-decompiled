// @flags /O2 /GL-
// Havok (third-party physics library): reads the settings of a box shape back, as a plain function that can
// stand in g_havok_box_shape_callback_table.

#include "havok_box_description_export.h"

struct s_havok_box_description;

class c_havok_box_description_source
{
public:
	void havok_box_export_description(s_havok_box_description *out) const;
};

// Copies the user value, radius and half extents of a box into a description.
// @retail 0x2fe240
void __cdecl havok_box_type_get_description(c_havok_box_description_source const *object, s_havok_box_description *out)
{
	object->havok_box_export_description(out);
}
