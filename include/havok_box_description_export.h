/* Reads the settings of a box shape back, as a plain function that can stand in
   g_Havok_box_shape_callback_table. */

#ifndef HAVOK_BOX_DESCRIPTION_EXPORT_H
#define HAVOK_BOX_DESCRIPTION_EXPORT_H

class c_havok_box_description_source;
struct s_havok_box_description;

/* Copies the user value, radius and half extents of a box into a description. */
void __cdecl havok_box_type_get_description(
	c_havok_box_description_source const *object, s_havok_box_description *out);

#endif
