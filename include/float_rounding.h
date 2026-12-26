/* The port rounds selected results to float where the console stores them in memory.
   port/compat/msvc.h supplies that rounding. The console compiler chooses its own stores. */

#ifndef FLOAT_ROUNDING_H
#define FLOAT_ROUNDING_H

#if GAME_BUILD && !defined(PORT_ROUNDED)
#define PORT_ROUNDED(x) (x)
#endif

#endif
