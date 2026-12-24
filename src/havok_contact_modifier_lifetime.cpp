// @flags /O2 /Ob1 /GL- /GX
#include "havok_contact_constraints.h"
#include <stddef.h>

typedef char contact_ids_offset[offsetof(c_havok_contact_constraint, ids) == 0x20 ? 1 : -1];
typedef char contact_points_offset[offsetof(c_havok_contact_constraint, points) == 0x34 ? 1 : -1];
typedef char contact_properties_offset[offsetof(c_havok_contact_constraint, properties) == 0x90 ? 1 : -1];

// Array members release their owned blocks in reverse declaration order.
// @retail 0x315510
c_havok_contact_constraint::~c_havok_contact_constraint() {}
// Adds a projected body velocity to the bias of two solver rows following the contact points.
// @retail 0x3155d0
c_havok_velocity_bias_contact::c_havok_velocity_bias_contact() {}
// Scales each inverse mass independently for the contact equations and restores both original values.
// @retail 0x315700
c_havok_mass_scaled_contact::c_havok_mass_scaled_contact() {}
// Provides shared contact storage and cleanup for the mass and velocity modifiers.
// @retail 0x3156c0
c_havok_modified_contact_base::~c_havok_modified_contact_base() {}
// @retail 0x3156d0 deleting c_havok_velocity_bias_contact
// @retail 0x315610 adjustor c_havok_velocity_bias_contact 8
