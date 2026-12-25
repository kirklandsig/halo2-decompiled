/* Havok applies a description to an existing rigid body. */

#ifndef HAVOK_BODY_AND_VOLUME_DESCRIPTIONS_H
#define HAVOK_BODY_AND_VOLUME_DESCRIPTIONS_H

class c_havok_bounds_volume_snapshot;
struct s_havok_bounds_volume_description;
class c_havok_box_volume_writer;

/* Fills the description with the properties and the two corners of the volume. */
void __cdecl havok_box_volume_export(
	c_havok_bounds_volume_snapshot const *object, s_havok_bounds_volume_description *description);

/* Applies the description. The volume's overlaps are brought up to date only when a corner has moved by
   more than 0.0001 on some axis. */
void __cdecl havok_box_volume_import(c_havok_box_volume_writer *object, void const *description);

#endif
