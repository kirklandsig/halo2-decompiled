/* Physics entities use the object registry for names and return a descriptor for their type. */

#ifndef PHYSLIB_ENTITY_REGISTRY_H
#define PHYSLIB_ENTITY_REGISTRY_H

enum { k_physlib_entity_allocation_tag = 0x28 };

/* Copy returns the full name length. A name of size bytes or more leaves no terminator.
   An unnamed entity returns zero without touching the buffer.
   Setting a null name removes it. Entities ignore the request to add a referenced object. */
#define PHYSLIB_ENTITY_REGISTRY \
	virtual unsigned int copy_name(char *buffer, unsigned int size); \
	virtual void set_name(char const *name); \
	virtual void *get_type_descriptor(); \
	virtual void add_referenced_object(unsigned long object) {}

#endif
