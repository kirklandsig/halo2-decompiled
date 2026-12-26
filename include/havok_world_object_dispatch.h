/* The physics world checks these base types to decide whether to add a query volume or install a
   collision filter. Installing a filter also rechecks existing pairs and overlaps. */

#ifndef HAVOK_WORLD_OBJECT_DISPATCH_H
#define HAVOK_WORLD_OBJECT_DISPATCH_H

#include "base_definitions.h"

struct s_havok_type_check_result
{
	bool value;

	s_havok_type_check_result(bool value_)
	{
		value = value_;
	}
};

/* A short view of c_havok_type_descriptor. The link at offset 0xc is its parent. */
class c_havok_type_chain_entry
{
public:
	long field_0;
	long field_4;
	long field_8;
	c_havok_type_chain_entry *next;
};

class c_havok_typed_object;

/* is_in starts at the object's own descriptor and follows next to each parent. */
class c_havok_type_check : public c_havok_type_chain_entry
{
public:
	s_havok_type_check_result is_in(c_havok_typed_object *owner) const;
};

struct s_havok_volume_class;
struct s_havok_filter_class;

extern s_havok_volume_class g_havok_query_volume_type;
extern s_havok_filter_class g_havok_filter_type;

/* A constraint between different nonfixed islands queues a merge. */
struct s_havok_world_constraint_view
{
	void *havok_world_add_constraint(void *constraint);
	void *havok_world_add_constraint(dword address) { return havok_world_add_constraint((void *)address); }
};

#endif
