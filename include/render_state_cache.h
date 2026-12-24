#ifndef RENDER_STATE_CACHE_H
#define RENDER_STATE_CACHE_H

#include "base_definitions.h"

/* The shadow copy of the render states: 0xa6 dwords at 0x4b81fc, indexed by
   D3DRENDERSTATETYPE. 0x222d0 stores each state here before it sets it, and
   retail keeps the 20 words below as entries of it. In the game build they are
   macros over it, so the readers see what 0x222d0 stored. The check build keeps
   them as separate globals, named for their retail addresses: folding them in
   moves the check build's data and costs matches (0x34a90, 0x34d90 and 0x185be0). */
extern dword g_4b81fc[0xa6];

#if GAME_BUILD // as separate globals these would never see what 0x222d0 stores
#define g_4b82e0 (g_4b81fc[57]) /* D3DRS_ZFUNC */
#define g_4b82e8 (g_4b81fc[59]) /* D3DRS_ALPHABLENDENABLE */
#define g_4b82ec (g_4b81fc[60]) /* D3DRS_ALPHATESTENABLE */
#define g_4b82f4 (g_4b81fc[62]) /* D3DRS_SRCBLEND */
#define g_4b82f8 (g_4b81fc[63]) /* D3DRS_DESTBLEND */
#define g_4b82fc (g_4b81fc[64]) /* D3DRS_ZWRITEENABLE */
#define g_4b8308 (g_4b81fc[67]) /* D3DRS_COLORWRITEENABLE */
#define g_4b8324 (g_4b81fc[74]) /* D3DRS_BLENDOP */
#define g_4b8330 (g_4b81fc[77]) /* D3DRS_POLYGONOFFSETZSLOPESCALE */
#define g_4b8334 (g_4b81fc[78]) /* D3DRS_POLYGONOFFSETZOFFSET */
#define g_4b8340 (g_4b81fc[81]) /* D3DRS_SOLIDOFFSETENABLE */
#define g_4b8344 (g_4b81fc[82]) /* D3DRS_DEPTHCLIPCONTROL */
#define g_4b8348 (g_4b81fc[83]) /* D3DRS_STIPPLEENABLE */
#define g_4b8424 (g_4b81fc[138]) /* D3DRS_FOGCOLOR */
#define g_4b8430 (g_4b81fc[141]) /* D3DRS_TWOSIDEDLIGHTING */
#define g_4b8438 (g_4b81fc[143]) /* D3DRS_ZENABLE */
#define g_4b843c (g_4b81fc[144]) /* D3DRS_STENCILENABLE */
#define g_4b8448 (g_4b81fc[147]) /* D3DRS_CULLMODE */
#define g_4b8450 (g_4b81fc[149]) /* D3DRS_ZBIAS */
#define g_4b8478 (g_4b81fc[159]) /* D3DRS_DXT1NOISEENABLE */
#endif

#endif
