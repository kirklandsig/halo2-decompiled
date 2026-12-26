/* Both mass queries return the reciprocal of inverse mass, or zero for a body with zero inverse mass. */

#ifndef HAVOK_BODY_MASS_H
#define HAVOK_BODY_MASS_H

#include "base_definitions.h"

/* The part of the motion that holds inverse mass. */
struct s_mass_definition
{
	byte unknown00[0x2c];
	real inverse_mass;
};

/* A rigid body reaches its mass through its current motion. */
struct s_mass_owner
{
	byte unknown00[0x3c];
	s_mass_definition *definition;

	real get_body_mass() const;
};

/* The motion can also report its mass directly. */
struct s_mass_holder
{
	byte unknown00[0x2c];
	real inverse_mass;

	real get_body_mass() const;
};

#endif
