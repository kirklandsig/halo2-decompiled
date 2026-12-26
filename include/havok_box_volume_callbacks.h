/* Saving and restoring a box query volume through its physics type descriptor. */

#ifndef HAVOK_BOX_VOLUME_CALLBACKS_H
#define HAVOK_BOX_VOLUME_CALLBACKS_H

class c_havok_bounds_volume_snapshot;
struct c_contact_query_bounds_info;
class c_havok_box_volume_writer;

/* Copies the shape, broad phase type, filter and both corners. The description must start with
   an empty property list because export appends the volume's properties. */
void __cdecl havok_box_volume_export(
	c_havok_bounds_volume_snapshot const *object, c_contact_query_bounds_info *description);

/* Updates the box volume from its description. The filter and properties always take effect.
   A change greater than 0.0001 on any axis of either corner replaces both bounds and updates
   overlaps if the volume is in a world. */
void __cdecl havok_box_volume_import(c_havok_box_volume_writer *object, void const *description);

#endif
