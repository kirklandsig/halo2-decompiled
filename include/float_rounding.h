#ifndef FLOAT_ROUNDING_H
#define FLOAT_ROUNDING_H

/* PORT_ROUNDED(x) rounds x to a float. The PC version uses it where the original game stores a value in memory
   that a compiler could keep unrounded in a register. port/compat/msvc.h defines it for the PC compilers. The
   original compiler makes that choice by itself, so for it the macro changes nothing. */
#if GAME_BUILD && !defined(PORT_ROUNDED)
#define PORT_ROUNDED(x) (x)
#endif

#endif
