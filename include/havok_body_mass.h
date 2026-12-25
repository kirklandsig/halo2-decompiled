#ifndef HAVOK_BODY_MASS_H
#define HAVOK_BODY_MASS_H

#include "base_definitions.h"

struct s_mass_definition
{
	byte unknown00[0x2c];
	real inverse_mass;
};

struct s_mass_owner
{
	byte unknown00[0x3c];
	s_mass_definition *definition;
	real get_body_mass() const;
};

// get_body_mass converts inverse mass to mass, returning zero for zero inverse mass.
struct s_mass_holder
{
	byte unknown00[0x2c];
	real inverse_mass;
	real get_body_mass() const;
};

#endif
