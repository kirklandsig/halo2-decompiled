/* This helper sets one texture stage state on the graphics device. */

#ifndef SAMPLER_STATE_H
#define SAMPLER_STATE_H

#include "base_definitions.h"
#include <xtl.h>

/* Passing the state type by reference keeps each call's update of the device's dirty flags separate. */
PRIVATE __forceinline void sampler_state_write(dword stage, D3DTEXTURESTAGESTATETYPE const &type, dword value)
{
    D3DDevice_SetTextureStageState(stage, type, value);
}

#endif
