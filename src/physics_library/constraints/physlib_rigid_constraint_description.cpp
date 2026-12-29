// @flags /O2 /GL-
// This description holds the settings common to all joints. It adds no fields to the base description,
// whose constructor sets both body pointers to null and the priority to zero.
#include "physlib_contact_row_builder.h"

// @retail 0x31b950
s_physlib_rigid_constraint_description::s_physlib_rigid_constraint_description()
{
}
