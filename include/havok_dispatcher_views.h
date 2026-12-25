// Two views of s_havok_collision_dispatcher share the same storage. One resets handlers and
// priorities for shape pairs. The other manages contact factories and alternate type masks.

#ifndef HAVOK_DISPATCHER_VIEWS_H
#define HAVOK_DISPATCHER_VIEWS_H
#include "havok_agent_table.h"
#include "havok_referenced_objects.h"

typedef void (__cdecl *s_havok_dispatch_query_callback)(void);

struct s_havok_agent_priority_cell
{
    char unknown0[2];
    char weight;
};

struct s_havok_agent_reset_view
{
    char unknown0[8];
    void *default_entry;
    char unknown_c[0x18c - 0xc];
    void *entry[32][32];
    s_havok_dispatch_query_callback first[32][32];
    s_havok_dispatch_query_callback second[32][32];
    s_havok_dispatch_query_callback third[32][32];
    s_havok_agent_priority_cell cell[32][32];

    void reset();
};

class c_havok_contact_factory_table
{
public:
	char unknown0[0xc];
	c_havok_referenced_object *entry[8][8];
	unsigned long masks[32];
	char unknown18c[0x4d90 - 0x18c];
	s_havok_substitutions alternate_types;

	void set_contact_factory_for_response_type(c_havok_referenced_object *object, long index);
	void havok_agent_table_merge_masks(long target, long source, long depth);
};

#endif
