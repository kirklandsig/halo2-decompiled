// Physics entities share four virtual methods for the object registry.
// These slots follow the deleting destructor in the virtual table.
#ifndef HAVOK_ENTITY_REGISTRY_H
#define HAVOK_ENTITY_REGISTRY_H

#define HAVOK_ENTITY_REGISTRY \
	virtual unsigned int copy_name(char *buffer, unsigned int size); \
	virtual void set_name(char const *name); \
	virtual void *get_type_descriptor(); \
	virtual void add_referenced_object(unsigned long) {}

#endif
