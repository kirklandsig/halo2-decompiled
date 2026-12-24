#ifndef LANE_A_CONTACT_MANAGER_H
#define LANE_A_CONTACT_MANAGER_H
#include "reference_base_318970.h"
#include "listener_world_315d20.h"
#include <string.h>
struct s_havok_contact_event_world;
void __cdecl havok_world_notify_contact_removed(s_havok_contact_event_world *, s_havok_contact_event_header *);
void __cdecl havok_entity_notify_contact_removed(s_havok_event_listener_groups *, s_havok_contact_event_header *);
void __cdecl havok_world_notify_contacts_processed(s_havok_contact_event_world *, s_havok_contact_event_header *);
void __cdecl havok_entity_notify_contacts_updated(s_havok_event_listener_groups *, s_havok_contact_event_header *);
// Reuse the canonical listener prefix. The delay occupies the low two bytes
// of its opaque capacity word at5c; byte-copy access avoids an incompatible
// second complete definition of the listener object.
typedef s_havok_event_listener_groups lane_a_contact_entity;
static __forceinline unsigned short lane_a_contact_delay(lane_a_contact_entity const *entity)
{
	unsigned short value;
	memcpy(&value,(unsigned char const *)entity + 0x5c,sizeof(value));
	return value;
}
// Existing generic s_havok_contact_event_header reserves the first16 bytes as opaque event
// payload. Populate that payload without constructing an incompatible object.
struct lane_a_contact_removed_payload
{
	unsigned short id;
	unsigned short unused;
	void *manager;
	lane_a_contact_entity *a, *b;
};
struct lane_a_contact_body;
struct lane_a_contact_processed_payload
{
	void *manager;
	lane_a_contact_body const *a, *b;
	void const *input;
};
struct lane_a_contact_body
{
	unsigned char unknown0[0x20];
	lane_a_contact_entity *entity;
};
struct lane_a_contact_point;
void __cdecl havok_contact_manager_free(c_havok_reference_base *);
class lane_a_simple_contact_manager : public c_havok_reference_base
{
public:
	static void *operator new(unsigned int size)
	{
		c_havok_reference_base *p = (c_havok_reference_base *)g_memory_2d88a0->allocate_block(size,0x1d);
		p->memory_size = (unsigned short)size;
		return p;
	}
	static void __cdecl operator delete(void *p) { havok_contact_manager_free((c_havok_reference_base *)p); }
	lane_a_simple_contact_manager(s_havok_contact_event_world *owner, lane_a_contact_entity *first, lane_a_contact_entity *second)
		: c_havok_reference_base(count_untouched)
	{
		// the earlier of the two delays first, then the fields (retail's order)
		unsigned short delay = lane_a_contact_delay(second);
		if (lane_a_contact_delay(first) < delay) delay = lane_a_contact_delay(first);
		world = owner;
		a = first;
		b = second;
		remaining = delay + 1;
	}
	s_havok_contact_event_world *world;
	lane_a_contact_entity *a, *b;
	long remaining;
	virtual unsigned short add(lane_a_contact_body const *, lane_a_contact_body const *, void const *, lane_a_contact_point const *);
	virtual void remove(unsigned short id);
	virtual void processed(lane_a_contact_body const *, lane_a_contact_body const *, void const *, void const *);
	virtual void cleanup();
	// Trivial folded default; canonical 0x11ca70 is marked in src/string_format_and_virtual_memory.cpp.
	virtual long reserve(void *) { return 0; }
	// Trivial folded default; canonical 0x11ca70 is marked in src/string_format_and_virtual_memory.cpp.
	virtual long has_toi(void *) { return 0; }
	virtual void process_toi(void *) {}
};
#endif
