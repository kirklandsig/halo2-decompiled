/* Sets how one texture stage samples a bitmap, including its filtering and how it treats the edges. */

#ifndef SAMPLER_STATE_H
#define SAMPLER_STATE_H

#include "base_definitions.h"
#include <xtl.h>

/* Sets one sampling property of a texture stage.
   The state type is passed by reference to match the original's code. */
PRIVATE __forceinline void sampler_state_write(dword stage, D3DTEXTURESTAGESTATETYPE const &type, dword value)
{
	D3DDevice_SetTextureStageState(stage, type, value);
}

#endif
