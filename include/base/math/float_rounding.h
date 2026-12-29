/* Marks where the original rounds a result to float precision and where it keeps extra precision.
   The floating-point unit can keep extra precision until the code stores the result as a float.
   Another compiler can round at different steps and change how bodies, vehicles and players move.
   GAME_BUILD is defined for the whole-game build and the port. The matching build, which compares
   functions with the original, leaves it undefined. In the matching build these names leave the
   original expressions and types in place or expand to nothing. */

#ifndef FLOAT_ROUNDING_H
#define FLOAT_ROUNDING_H

#if GAME_BUILD

/* Marks a result that the original stores and rounds to float here.
   The port supplies its own definition in port/compat/msvc.h.
   The fallback below leaves the expression unchanged. */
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

/* Leave the macro arguments without enclosing parentheses to match the original's code.
   Parentheses change the code the original compiler generates for subtraction or a change of sign
   (physlib_contact_build, interpolate_sweep). Do not pass a sum to these macros and then multiply
   the result. The multiplication would apply only to the last term. */
#undef PORT_ROUNDED
#define PORT_ROUNDED(x) x
#define PORT_ROUND(variable)
#define PORT_UNROUNDED(x) x
#define unrounded_real float
#define unrounded_sqrtf(x) sqrtf(x)

#endif

#endif
