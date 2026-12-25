/* Reserves room in the graphics device's command buffer, so that drawing code can write its commands there
   directly. */

#ifndef PUSH_BUFFER_RESERVE_H
#define PUSH_BUFFER_RESERVE_H

#include "base_definitions.h"

/* Sets out to a place in the command buffer with room for count dwords, first having the device write its
   pending state. */
bool __fastcall push_buffer_reserve(dword **out, long count);

#endif
