/* The export callback copies the shape's user value and appends the sphere centres and radii to the
   description without clearing existing entries. */

#ifndef HAVOK_MULTISPHERE_DESCRIPTION_EXPORT_H
#define HAVOK_MULTISPHERE_DESCRIPTION_EXPORT_H

class c_havok_multisphere_source;
struct s_havok_multisphere_description;

void __cdecl havok_multisphere_type_get_description(
	c_havok_multisphere_source const *object, s_havok_multisphere_description *out);

#endif
