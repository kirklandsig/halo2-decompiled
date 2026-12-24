// Physics entities share four virtual methods for the object registry.
// These slots follow the deleting destructor in the virtual table.
#ifndef HAVOK_ENTITY_REGISTRY_H
#define HAVOK_ENTITY_REGISTRY_H

#define ENTITY_REGISTRY_30BEB0 \
	virtual unsigned int v1(char *buffer, unsigned int size); \
	virtual void v2(char const *name); \
	virtual void *v3(); \
	virtual void v4(unsigned long) {}

#endif
