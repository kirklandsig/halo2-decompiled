/* A byte that the original's code declares as a bool although it holds more than true and false, such as a kind of
   damage with two flags. Another compiler takes any bool for 0 or 1, so the PC version declares what the byte is. */

#ifndef WHOLE_BYTE_H
#define WHOLE_BYTE_H

#include "base_definitions.h"

#if GAME_BUILD
typedef byte t_whole_byte;
#else
#define t_whole_byte bool
#endif

#endif
