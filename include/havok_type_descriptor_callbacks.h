/* The descriptor callbacks build a type from its settings and export six of the eight settings fields. */

#ifndef HAVOK_TYPE_DESCRIPTOR_CALLBACKS_H
#define HAVOK_TYPE_DESCRIPTOR_CALLBACKS_H

class c_havok_type_descriptor_values;
struct s_havok_type_description;
class c_havok_type_descriptor;
struct s_havok_type_descriptor_settings;

/* The output has the layout of s_havok_type_descriptor_settings. The declared item list and count
   keep their previous values, or zero if havok_type_description_construct cleared the record first. */
void __cdecl havok_type_descriptor_get_description(
	c_havok_type_descriptor_values const *object, s_havok_type_description *out);

/* Returns a new descriptor sharing the lists in values. */
c_havok_type_descriptor *__cdecl havok_type_descriptor_create(s_havok_type_descriptor_settings const &values);

#endif
