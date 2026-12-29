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

/* Turns off what else a texture stage can do to a sample: anisotropy, a bias or lower limit for the mipmaps, signed
   colors and the test that drops transparent pixels. */
PRIVATE __forceinline void sampler_clear_adjustments(dword stage)
{
	sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
	sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
}

/* Sets the stage to sample the nearest texture pixel without mipmaps, clamps coordinates to the texture edges
   and clears the adjustments above. */
PRIVATE __forceinline void sampler_clamp_unsmoothed(dword stage)
{
	sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_POINT);
	sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_POINT);
	sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	sampler_clear_adjustments(stage);
}

#endif
