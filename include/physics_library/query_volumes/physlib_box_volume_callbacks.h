/* Copies the settings of a box query volume into a description and back. The volume keeps a list of the bodies
   that overlap an axis-aligned box.
   The physics type descriptor g_physlib_box_volume_type reaches both functions through its callback table. */

#ifndef PHYSLIB_BOX_VOLUME_CALLBACKS_H
#define PHYSLIB_BOX_VOLUME_CALLBACKS_H

class c_physlib_bounds_volume_export_view;
struct c_contact_query_bounds_info;
class c_physlib_box_volume_writer;

/* Copies the shape, broad phase type, filter and both corners. The description must start with
   an empty property list because export appends the volume's properties. */
void __cdecl physlib_box_volume_export(
	c_physlib_bounds_volume_export_view const *object, c_contact_query_bounds_info *description);

/* Updates the box volume from its description. The filter and properties always take effect.
   A change greater than 0.0001 on any axis of either corner replaces both bounds and updates
   overlaps if the volume is in a world. */
void __cdecl physlib_box_volume_import(
	c_physlib_box_volume_writer *object, c_contact_query_bounds_info const *description);

#endif
