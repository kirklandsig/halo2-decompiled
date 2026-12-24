#ifndef HAVOK_SIMPLE_CONTACT_MANAGER_H
#define HAVOK_SIMPLE_CONTACT_MANAGER_H
#include "havok_reference_base.h"
#include "havok_event_listeners.h"
#include <string.h>
struct s_havok_contact_event_world;
void __cdecl havok_world_notify_contact_removed(s_havok_contact_event_world *, s_havok_contact_event_header *);
void __cdecl havok_entity_notify_contact_removed(s_havok_event_listener_groups *, s_havok_contact_event_header *);
void __cdecl havok_world_notify_contacts_processed(s_havok_contact_event_world *, s_havok_contact_event_header *);
void __cdecl havok_entity_notify_contacts_updated(s_havok_event_listener_groups *, s_havok_contact_event_header *);
// Reuse the canonical listener prefix. The delay occupies the low two bytes
// of its opaque capacity word at5c; byte-copy access avoids an incompatible
// second complete definition of the listener object.
typedef s_havok_event_listener_groups s_havok_contact_entity;
static __forceinline unsigned short havok_contact_delay(s_havok_contact_entity const *entity)
{
	unsigned short value;
	memcpy(&value,(unsigned char const *)entity + 0x5c,sizeof(value));
	return value;
}
// Existing generic s_havok_contact_event_header reserves the first16 bytes as opaque event
// payload. Populate that payload without constructing an incompatible object.
struct s_havok_contact_removed_payload
{
	unsigned short id;
	unsigned short unused;
	void *manager;
	s_havok_contact_entity *a, *b;
};
struct s_havok_contact_entity_body;
struct s_havok_contact_processed_payload
{
	void *manager;
	s_havok_contact_entity_body const *a, *b;
	void const *input;
};
struct s_havok_contact_entity_body
{
	unsigned char unknown0[0x20];
	s_havok_contact_entity *entity;
};
struct s_havok_contact_point_plane;
void __cdecl havok_contact_manager_free(c_havok_reference_base *);
class c_havok_simple_contact_manager : public c_havok_reference_base
{
public:
	static void *operator new(unsigned int size)
	{
		c_havok_reference_base *p = (c_havok_reference_base *)g_havok_block_allocator->allocate_block(size,0x1d);
		p->memory_size = (unsigned short)size;
		return p;
	}
	static void __cdecl operator delete(void *p) { havok_contact_manager_free((c_havok_reference_base *)p); }
	c_havok_simple_contact_manager(s_havok_contact_event_world *owner, s_havok_contact_entity *first, s_havok_contact_entity *second)
		: c_havok_reference_base(count_untouched)
	{
		// the earlier of the two delays first, then the fields (retail's order)
		unsigned short delay = havok_contact_delay(second);
		if (havok_contact_delay(first) < delay) delay = havok_contact_delay(first);
		world = owner;
		a = first;
		b = second;
		remaining = delay + 1;
	}
	s_havok_contact_event_world *world;
	s_havok_contact_entity *a, *b;
	long remaining;
	virtual unsigned short add(s_havok_contact_entity_body const *, s_havok_contact_entity_body const *, void const *, s_havok_contact_point_plane const *);
	virtual void remove(unsigned short id);
	virtual void processed(s_havok_contact_entity_body const *, s_havok_contact_entity_body const *, void const *, void const *);
	virtual void cleanup();
	// Trivial folded default; canonical callback_return_zero is marked in src/string_format_and_virtual_memory.cpp.
	virtual long reserve(void *) { return 0; }
	// Trivial folded default; canonical callback_return_zero is marked in src/string_format_and_virtual_memory.cpp.
	virtual long has_toi(void *) { return 0; }
	virtual void process_toi(void *) {}
};
#endif
