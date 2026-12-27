// @flags /O2 /Ob1 /GL-
// Havok constraints export both bodies and the priority to a description. Importing a description
// changes only the priority and keeps both bodies.
#include "havok_constraint_types.h"

// @retail 0x319280
s_havok_constraint_description::s_havok_constraint_description()
{
	body_a = 0;
	body_b = 0;
	priority = 0;
}

// @retail 0x31b970
void c_havok_constraint::export_base(s_havok_constraint_description *description) const
{
	description->body_a = body_a;
	description->body_b = body_b;
	description->priority = priority;
}

// Takes over the priority only. The constraint keeps its bodies.
// @retail 0x31b960
void c_havok_constraint::import_base(s_havok_constraint_description const *description)
{
	priority = description->priority;
}
