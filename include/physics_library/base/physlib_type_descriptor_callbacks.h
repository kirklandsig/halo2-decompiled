/* Type descriptors have a type of their own. Its callbacks create a descriptor from its settings and
   copy six of the eight fields back. */

#ifndef PHYSLIB_TYPE_DESCRIPTOR_CALLBACKS_H
#define PHYSLIB_TYPE_DESCRIPTOR_CALLBACKS_H

/* The record that export fills. It is s_physlib_type_descriptor_settings with every field as a word, because
   export copies addresses as words. The settings put callbacks before the parent,
   while the live c_physlib_type_descriptor puts the parent first. */
struct s_physlib_type_description
{
	long type_name;
	long callbacks;
	long parent_type;
	long description_size;
	long declared_items;
	long declared_item_count;
	long members;
	long member_count;
};

/* A view of the live c_physlib_type_descriptor with every field as a word. get copies six of the eight
   settings and leaves the declared item list and count in out alone. */
class c_physlib_type_descriptor_values
{
public:
	long reference_header[2];
	long type_name;
	long parent_type;
	long callbacks;
	long description_size;
	long declared_items;
	long declared_item_count;
	long members;
	long member_count;

	void get(s_physlib_type_description *out) const;
};

class c_physlib_type_descriptor;
struct s_physlib_type_descriptor_settings;

/* Copies six fields from the descriptor into a record with the layout of s_physlib_type_descriptor_settings.
   The declared item list and count keep their previous values. Both are zero if
   physlib_type_description_construct cleared the record first. */
void __cdecl physlib_type_descriptor_get_description(
	c_physlib_type_descriptor_values const *object, s_physlib_type_description *out);

/* Returns a new descriptor sharing the lists in values. */
c_physlib_type_descriptor *__cdecl physlib_type_descriptor_create(s_physlib_type_descriptor_settings const &values);

#endif
