/* The physics type descriptor can read back the settings of a box shape. */

#ifndef HAVOK_BOX_DESCRIPTION_EXPORT_H
#define HAVOK_BOX_DESCRIPTION_EXPORT_H

class c_havok_box_description_source;
struct s_havok_box_description;

/* Copies the user value, radius and half extents into a description. The fourth component holds the
   smallest half extent. */
void __cdecl havok_box_type_get_description(
	c_havok_box_description_source const *object, s_havok_box_description *out);

#endif
