/* Saving and restoring a box query volume through its physics type descriptor. */

#ifndef HAVOK_BOX_VOLUME_CALLBACKS_H
#define HAVOK_BOX_VOLUME_CALLBACKS_H

class c_havok_bounds_volume_snapshot;
struct s_havok_bounds_volume_description;
class c_havok_box_volume_writer;

/* Fills the description with the properties and the two corners of the volume. */
void __cdecl havok_box_volume_export(
	c_havok_bounds_volume_snapshot const *object, s_havok_bounds_volume_description *description);

/* Always applies the filter and properties. A change greater than 0.0001 on any axis of either corner
   replaces both bounds and updates overlaps if the volume is in a world. */
void __cdecl havok_box_volume_import(c_havok_box_volume_writer *object, void const *description);

#endif
