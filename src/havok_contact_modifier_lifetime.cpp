// @flags /O2 /Ob1 /GL- /GX
// Destructors for the contact constraint and the base of its modified forms, and constructors for the
// mass-scaled and velocity-bias subclasses. The subclasses add no fields to the contact constraint.
// havok_contact_constraint_build.cpp constructs one object of each to get its virtual table. Installing a
// modifier stores that table in an existing contact. The constraint releases its arrays in reverse
// declaration order.

#include "havok_contact_constraints.h"
#include "layout_checks.h"

CHECK_OFFSET(c_havok_contact_constraint, ids, 0x20);
CHECK_OFFSET(c_havok_contact_constraint, points, 0x34);
CHECK_OFFSET(c_havok_contact_constraint, properties, 0x90);

// @retail 0x315510
c_havok_contact_constraint::~c_havok_contact_constraint()
{
}

// @retail 0x3155d0
c_havok_velocity_bias_contact::c_havok_velocity_bias_contact()
{
}

// @retail 0x315700
c_havok_mass_scaled_contact::c_havok_mass_scaled_contact()
{
}

// @retail 0x3156c0
c_havok_modified_contact_base::~c_havok_modified_contact_base()
{
}

// @retail 0x3156d0 deleting c_havok_velocity_bias_contact
// @retail 0x315610 adjustor c_havok_velocity_bias_contact 8
