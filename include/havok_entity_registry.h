/* Physics entities use the object registry for names and return a descriptor for their type. */

#ifndef HAVOK_ENTITY_REGISTRY_H
#define HAVOK_ENTITY_REGISTRY_H

/* Copy returns the full name length, or zero without touching the buffer for an unnamed entity.
   Setting a null name removes it. Entities ignore the request to add a referenced object. */
#define HAVOK_ENTITY_REGISTRY \
	virtual unsigned int copy_name(char *buffer, unsigned int size); \
	virtual void set_name(char const *name); \
	virtual void *get_type_descriptor(); \
	virtual void add_referenced_object(unsigned long object) {}

#endif
