/* PORT_ROUNDED marks results the console stores as floats. The port supplies the rounding in
   port/compat/msvc.h. If GAME_BUILD has no such definition, this header leaves the value alone. */

#ifndef FLOAT_ROUNDING_H
#define FLOAT_ROUNDING_H

#if GAME_BUILD && !defined(PORT_ROUNDED)
#define PORT_ROUNDED(x) (x)
#endif

#endif
