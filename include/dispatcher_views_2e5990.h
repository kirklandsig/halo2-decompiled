#ifndef DISPATCHER_VIEWS_2E5990_H
#define DISPATCHER_VIEWS_2E5990_H
#include "agent_table_2e5d50.h"
#include "reference_counted_2d88a0.h"

typedef void (__cdecl *handler_2e5990)(void);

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
    handler_2e5990 first[32][32];
    handler_2e5990 second[32][32];
    handler_2e5990 third[32][32];
    s_havok_agent_priority_cell cell[32][32];

    void reset();
};

// The same dispatcher as s_havok_collision_dispatcher, viewed through its reference table and
// alternate-type masks. These declarations are shared with the callers.
class c_havok_contact_factory_table
{
public:
	char unknown0[0xc];
	c_havok_referenced_object *entry[8][8];
	unsigned long masks[32];
	char unknown18c[0x4d90 - 0x18c];
	alternate_types_2e5d50 alternate_types;

	void set_all(c_havok_referenced_object *object, long index);
	void havok_agent_table_merge_masks(long target, long source, long depth);
};

#endif
