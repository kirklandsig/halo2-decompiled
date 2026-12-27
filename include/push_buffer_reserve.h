/* Reserves room in the graphics device's command buffer, so that drawing code can write its commands there
   directly. */

#ifndef PUSH_BUFFER_RESERVE_H
#define PUSH_BUFFER_RESERVE_H

#include "base_definitions.h"

/* Reserves room in the command buffer for count dwords, stores its start in *out and returns true.
   On success it writes pending device state first. Advance the pointer as commands are written
   and pass the end to D3DDevice_EndPush. Requests for 2048 dwords or more set *out to null and
   return false. */
bool __fastcall push_buffer_reserve(dword **out, long count);

#endif
