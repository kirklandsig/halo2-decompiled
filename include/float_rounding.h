/* Where the original rounds a number and where it does not. Its float unit holds a number exactly until the code stores
   it. Another compiler rounds in other places, and then bodies, vehicles and players would move a little differently.
   These names say what the original does. In the matching build each is the plain expression, or nothing at all. */

#ifndef FLOAT_ROUNDING_H
#define FLOAT_ROUNDING_H

#if GAME_BUILD

/* A number that the original stores, and so rounds, at this place. port/compat/msvc.h has the port's form. */
#ifndef PORT_ROUNDED
#define PORT_ROUNDED(x) (x)
#endif

/* Rounds a variable that the original has stored by now. */
#define PORT_ROUND(variable) variable = PORT_ROUNDED(variable)

/* A factor or term that keeps the calculation around it unrounded until the result is stored. */
#define PORT_UNROUNDED(x) (double)(x)

/* The type of a variable that the original keeps on the float unit and never stores, and a root of such a number. */
typedef double unrounded_real;
#define unrounded_sqrtf(x) sqrt(x)

#else

/* No brackets here: with them the original compiler makes other code of a difference or of a changed sign
   (havok_contact_build, interpolate_sweep). So give these names no sum that a factor follows. */
#undef PORT_ROUNDED
#define PORT_ROUNDED(x) x
#define PORT_ROUND(variable)
#define PORT_UNROUNDED(x) x
#define unrounded_real float
#define unrounded_sqrtf(x) sqrtf(x)

#endif

#endif
