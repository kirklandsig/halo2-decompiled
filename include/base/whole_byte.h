/* Some fields use more than one bit, such as the six-bit damage kind with a two-bit modifier.
   Another compiler can assume a bool is 0 or 1, so the PC port and the whole-game
   build (GAME_BUILD) use byte. The build that compares functions with the original keeps bool. */

#ifndef WHOLE_BYTE_H
#define WHOLE_BYTE_H

#include "base_definitions.h"

#if GAME_BUILD
typedef byte t_whole_byte;
#else
#define t_whole_byte bool
#endif

#endif
