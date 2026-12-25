// @flags /O2 /Ob1 /GL-

#include "havok_contact_constraints.h"

// @retail 0x3155f0
void c_havok_velocity_bias_contact::info(s_havok_constraint_info *output) const
{
	s_havok_constraint_info *sizes = (s_havok_constraint_info *)output;
	c_havok_default_contact_constraint::info((s_havok_constraint_info *)sizes);
	sizes->operation_bytes += 0x28;
}

// @retail 0x315720
void c_havok_mass_scaled_contact::info(s_havok_constraint_info *output) const
{
	s_havok_constraint_info *sizes = (s_havok_constraint_info *)output;
	c_havok_default_contact_constraint::info((s_havok_constraint_info *)sizes);
	sizes->operation_bytes += 0x88;
}
