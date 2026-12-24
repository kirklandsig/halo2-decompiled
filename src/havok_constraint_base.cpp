// @flags /O2 /Ob1 /GL-
// Havok (third-party physics library): the part that the descriptions of all constraints share, which is the
// two bodies and the priority, and its exchange with a constraint.
#include "havok_constraint_types.h"

// @retail 0x319280
s_havok_constraint_description::s_havok_constraint_description()
{
	body_a = 0;
	body_b = 0;
	priority = 0;
}

// @retail 0x31b970
void c_havok_constraint::export_base(s_havok_constraint_description *d) const
{
	d->body_a = body_a;
	d->body_b = body_b;
	d->priority = priority;
}

// Takes over the priority only. The constraint keeps its bodies.
// @retail 0x31b960
void c_havok_constraint::import_base(s_havok_constraint_description const *d)
{
	priority = d->priority;
}
