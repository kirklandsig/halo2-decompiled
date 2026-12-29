// @flags /O2 /Ob1 /GL-
// The part of export and import that all constraints share. A constraint is a joint or a contact
// between two bodies. A description is a record that holds the settings of a constraint.
// Export writes both bodies and the priority. Import changes only the priority and keeps both bodies.
#include "physlib_constraint_types.h"

// @retail 0x319280
s_physlib_constraint_description::s_physlib_constraint_description()
{
	body_a = 0;
	body_b = 0;
	priority = 0;
}

// @retail 0x31b970
void c_physlib_constraint::export_base(s_physlib_constraint_description *description) const
{
	description->body_a = body_a;
	description->body_b = body_b;
	description->priority = priority;
}

// Takes over the priority only. The constraint keeps its bodies.
// @retail 0x31b960
void c_physlib_constraint::import_base(s_physlib_constraint_description const *description)
{
	priority = description->priority;
}
