// @flags /O2 /Ob1 /GL-
// Modified contact constraints add extra operation bytes to the base contact's solver requirements.

#include "physlib_contact_constraints.h"

// A callback has an 8-byte header. Velocity uses one 0x20-byte payload.
// Mass scaling adds a 0x18-byte modifier header and two 0x30-byte payloads with their headers.
#define k_velocity_bias_operation_bytes 0x28
#define k_mass_scale_operation_bytes 0x88

// Reports the base contact constraint sizes plus the operation space for the velocity bias callback.
// @retail 0x3155f0
void c_physlib_velocity_bias_contact::info(s_physlib_constraint_info *output) const
{
	s_physlib_constraint_info *sizes = (s_physlib_constraint_info *)output;
	c_physlib_default_contact_constraint::info((s_physlib_constraint_info *)sizes);
	sizes->operation_bytes += k_velocity_bias_operation_bytes;
}

// Reports the base contact constraint sizes plus the operation space for the mass scaling callbacks.
// @retail 0x315720
void c_physlib_mass_scaled_contact::info(s_physlib_constraint_info *output) const
{
	s_physlib_constraint_info *sizes = (s_physlib_constraint_info *)output;
	c_physlib_default_contact_constraint::info((s_physlib_constraint_info *)sizes);
	sizes->operation_bytes += k_mass_scale_operation_bytes;
}
