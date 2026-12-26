// @flags /O2 /Ob1 /GL-
// Modified contact constraints add extra operation bytes to the base contact's solver requirements.

#include "havok_contact_constraints.h"

#define k_velocity_bias_operation_bytes 0x28
#define k_mass_scale_operation_bytes 0x88

// Reports the base contact constraint sizes plus the operation space for the velocity bias callback.
// @retail 0x3155f0
void c_havok_velocity_bias_contact::info(s_havok_constraint_info *output) const
{
	s_havok_constraint_info *sizes = (s_havok_constraint_info *)output;
	c_havok_default_contact_constraint::info((s_havok_constraint_info *)sizes);
	sizes->operation_bytes += k_velocity_bias_operation_bytes;
}

// Reports the base contact constraint sizes plus the operation space for the mass scaling callbacks.
// @retail 0x315720
void c_havok_mass_scaled_contact::info(s_havok_constraint_info *output) const
{
	s_havok_constraint_info *sizes = (s_havok_constraint_info *)output;
	c_havok_default_contact_constraint::info((s_havok_constraint_info *)sizes);
	sizes->operation_bytes += k_mass_scale_operation_bytes;
}
