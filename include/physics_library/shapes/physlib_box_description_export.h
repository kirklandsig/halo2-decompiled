/* The physics type descriptor can read back the settings of a box shape. */

#ifndef PHYSLIB_BOX_DESCRIPTION_EXPORT_H
#define PHYSLIB_BOX_DESCRIPTION_EXPORT_H

class c_physlib_box_description_source;
struct s_physlib_box_description;

/* Copies the user value, radius and half extents into a description. The fourth component holds the
   smallest half extent. */
void __cdecl physlib_box_type_get_description(
	c_physlib_box_description_source const *object, s_physlib_box_description *out);

#endif
