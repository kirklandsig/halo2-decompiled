/* port/graphics/graphics_calls_after.c handles the game's calls that need
   the device's work to finish. They cover memory access, resource creation,
   acquisition and release, the end of a picture and the device itself.
   With a second drawing thread, the game's main thread waits for every
   queued call before using the device itself. Swap can instead close
   the picture with one last queued call.
   Only the main thread can wait. If another game thread tries to wait,
   port_calls_finish reports it and returns without waiting (graphics_calls.c). */

#define _GNU_SOURCE
#include "graphics_calls_internal.h"
#include "graphics_cores.h"
#include "graphics_target.h"

/* Finish even the commands the game wrote without calling EndPush.
   A lock can immediately overwrite memory those commands read. */
static void port_calls_sync(void)
{
	port_calls_finish();
	port_push_catch_up();
}

#define PORT_CALL_AFTER(type, name, symbol, parameters, arguments) \
	PORT_CALL_NAMED(name, symbol); \
	type WINAPI port_game_##name parameters \
	{ \
		port_calls_sync(); \
		return port_##name arguments; \
	}

/* the memory the game is about to write, or reads.
   D3DResource_IsBusy waits and returns FALSE. InsertCallback runs its callback now.
   An app can skip it during shutdown or if it cannot allocate a callback stack. */
PORT_CALL_AFTER(void, D3DDevice_IsBusy, "_D3DDevice_IsBusy@0", (void), ())
PORT_CALL_AFTER(void, D3DDevice_FlushVertexCache, "_D3DDevice_FlushVertexCache@0", (void), ())
PORT_CALL_AFTER(void, D3DDevice_InsertCallback, "_D3DDevice_InsertCallback@12",
	(port_d3dcallbacktype type, D3DCALLBACK callback, DWORD context), (type, callback, context))
PORT_CALL_AFTER(BOOL, D3DResource_IsBusy, "_D3DResource_IsBusy@4", (struct D3DResource *resource), (resource))
PORT_CALL_AFTER(void, D3DResource_BlockUntilNotBusy, "_D3DResource_BlockUntilNotBusy@4", (struct D3DResource *resource),
	(resource))
PORT_CALL_AFTER(void, D3DTexture_LockRect, "_D3DTexture_LockRect@20",
	(struct D3DTexture *texture, UINT level, D3DLOCKED_RECT *locked, void const *rectangle, DWORD flags),
	(texture, level, locked, rectangle, flags))
PORT_CALL_AFTER(void, D3DTexture_UnlockRect, "_D3DTexture_UnlockRect@8", (struct D3DTexture *texture, UINT level),
	(texture, level))
PORT_CALL_AFTER(void, D3DCubeTexture_LockRect, "_D3DCubeTexture_LockRect@24",
	(struct D3DCubeTexture *texture, D3DCUBEMAP_FACES face, UINT level, D3DLOCKED_RECT *locked, void const *rectangle,
	DWORD flags), (texture, face, level, locked, rectangle, flags))
PORT_CALL_AFTER(void, D3DCubeTexture_UnlockRect, "_D3DCubeTexture_UnlockRect@12",
	(struct D3DCubeTexture *texture, D3DCUBEMAP_FACES face, UINT level), (texture, face, level))
PORT_CALL_AFTER(void, D3DVolumeTexture_LockBox, "_D3DVolumeTexture_LockBox@20",
	(struct D3DVolumeTexture *texture, UINT level, D3DLOCKED_BOX *locked, void const *box, DWORD flags),
	(texture, level, locked, box, flags))
PORT_CALL_AFTER(void, D3DVolumeTexture_UnlockBox, "_D3DVolumeTexture_UnlockBox@8",
	(struct D3DVolumeTexture *texture, UINT level), (texture, level))
PORT_CALL_AFTER(D3DCOLOR *, D3DPalette_Lock2, "_D3DPalette_Lock2@8", (struct D3DPalette *palette, DWORD flags),
	(palette, flags))
PORT_CALL_AFTER(void, D3DPalette_Unlock, "_D3DPalette_Unlock@4", (struct D3DPalette *palette), (palette))
PORT_CALL_AFTER(void, D3DSurface_LockRect, "_D3DSurface_LockRect@16",
	(struct D3DSurface *surface, D3DLOCKED_RECT *locked, void const *rectangle, DWORD flags),
	(surface, locked, rectangle, flags))
PORT_CALL_AFTER(void, D3DSurface_UnlockRect, "_D3DSurface_UnlockRect@4", (struct D3DSurface *surface), (surface))

/* resources made, taken and released */
PORT_CALL_AFTER(struct D3DTexture *, D3DDevice_CreateTexture2, "_D3DDevice_CreateTexture2@28",
	(UINT width, UINT height, UINT depth, UINT levels, DWORD usage, D3DFORMAT format, port_d3dresourcetype type),
	(width, height, depth, levels, usage, format, type))
PORT_CALL_AFTER(struct D3DPalette *, D3DDevice_CreatePalette2, "_D3DDevice_CreatePalette2@4", (D3DPALETTESIZE size), (size))
PORT_CALL_AFTER(struct D3DSurface *, D3DTexture_GetSurfaceLevel2, "_D3DTexture_GetSurfaceLevel2@8",
	(struct D3DTexture *texture, UINT level), (texture, level))
PORT_CALL_AFTER(void, D3DResource_Register, "_D3DResource_Register@8", (struct D3DResource *resource, void *data),
	(resource, data))
PORT_CALL_AFTER(void, D3DTexture_Register, "_D3DTexture_Register@8", (struct D3DTexture *texture, void *data),
	(texture, data))
PORT_CALL_AFTER(void, D3DResource_Release, "_D3DResource_Release@4", (struct D3DResource *resource), (resource))
PORT_CALL_AFTER(void, D3DDevice_GetBackBuffer, "_D3DDevice_GetBackBuffer@12",
	(int index, DWORD type, PORT_ADDRESS(struct D3DSurface *) *out), (index, type, out))
PORT_CALL_AFTER(struct D3DSurface *, D3DDevice_GetBackBuffer2, "_D3DDevice_GetBackBuffer2@4", (int index), (index))
PORT_CALL_AFTER(void, D3DDevice_GetDepthStencilSurface, "_D3DDevice_GetDepthStencilSurface@4",
	(PORT_ADDRESS(struct D3DSurface *) *out), (out))

/* the picture's end and what goes with it */
PORT_CALL_AFTER(void, D3DDevice_PersistDisplay, "_D3DDevice_PersistDisplay@0", (void), ())
PORT_CALL_AFTER(void, D3DDevice_SetFlickerFilter, "_D3DDevice_SetFlickerFilter@4", (DWORD filter), (filter))
PORT_CALL_AFTER(void, D3DDevice_SetSoftDisplayFilter, "_D3DDevice_SetSoftDisplayFilter@4", (BOOL enable), (enable))
/* back_buffer_swap sets unit scale on BOTH sides of Swap. The device only
   stores those two floats, which no draw or present reads. A different
   scale can also change the notes, so wait for those. */
PORT_CALL_NAMED(D3DDevice_SetBackBufferScale, "_D3DDevice_SetBackBufferScale@8");
void WINAPI port_game_D3DDevice_SetBackBufferScale(float x, float y)
{
	if (x != 1.0f || y != 1.0f)
		port_calls_sync();
	port_D3DDevice_SetBackBufferScale(x, y);
}
PORT_CALL_AFTER(void, D3DDevice_SetGammaRamp, "_D3DDevice_SetGammaRamp@8", (DWORD flags, D3DGAMMARAMP const *ramp),
	(flags, ramp))

/* Two more calls that wait as those above do, for a resource's memory and for a surface's place in a texture.
   The game calls them by Microsoft C++ names, so they are written out here under those names. PORT_CC gives
   the letter of the calling convention (symbol_names.h). */
void __stdcall port_game_BlockOnResource(struct D3DResource *resource)
	__asm__("?BlockOnResource@D3D@@Y" PORT_CC("G") "XPAUD3DResource@@@Z");
void __stdcall port_game_BlockOnResource(struct D3DResource *resource)
{
	port_calls_sync();
	port_BlockOnResource(resource);
}

void __stdcall port_game_FindSurfaceWithinTexture(struct D3DPixelContainer *container, DWORD face, UINT level,
	PORT_ADDRESS(BYTE *) *bits, DWORD *pitch, DWORD *width, DWORD *height, DWORD *slice)
	__asm__("?FindSurfaceWithinTexture@PixelJar@D3D@@Y" PORT_CC("G") "XPAUD3DPixelContainer@@KIPAPAEPAK222@Z");
void __stdcall port_game_FindSurfaceWithinTexture(struct D3DPixelContainer *container, DWORD face, UINT level,
	PORT_ADDRESS(BYTE *) *bits, DWORD *pitch, DWORD *width, DWORD *height, DWORD *slice)
{
	port_calls_sync();
	port_FindSurfaceWithinTexture(container, face, level, bits, pitch, width, height, slice);
}

/* Drain the queue and keep calls on the game thread until a clear opens it again. */
static void port_calls_close(void)
{
	port_calls_sync();
	port_calls_open = 0;
}

/* What the game's thread does before each picture. The program's start gives it
   (port/link/start.cpp); this folder's tests have none. It is not called by its
   name: on the Mac the game is an image of its own, in which this side finds no
   names. Before the picture, since the phone's app can pause the game in it. */
static void (*before_picture)(void);

void port_graphics_before_picture(void (*call)(void));
void port_graphics_before_picture(void (*call)(void))
{
	before_picture = call;
}

PORT_CALL_NAMED(D3DDevice_Swap, "_D3DDevice_Swap@4");
void WINAPI port_game_D3DDevice_Swap(DWORD flags)
{
	if (before_picture)
		before_picture();
	if (!port_calls_swap(flags))
	{
		port_calls_close();
		port_D3DDevice_Swap(flags);
	}
}

/* ---- the device made, made anew and given up, and what asks nothing of it ---- */

PORT_CALL_NAMED(Direct3D_CreateDevice, "_Direct3D_CreateDevice@24");
void WINAPI port_game_Direct3D_CreateDevice(UINT adapter, port_d3ddevtype type, void *window, DWORD flags,
	D3DPRESENT_PARAMETERS *parameters, PORT_ADDRESS(struct D3DDevice *) *device)
{
	port_calls_close();
	port_Direct3D_CreateDevice(adapter, type, window, flags, parameters, device);
	port_cores_game();
}

PORT_CALL_NAMED(D3DDevice_Reset, "_D3DDevice_Reset@4");
void WINAPI port_game_D3DDevice_Reset(D3DPRESENT_PARAMETERS *parameters)
{
	port_calls_close();
	port_D3DDevice_Reset(parameters);
}

PORT_CALL_NAMED(D3DDevice_Release, "_D3DDevice_Release@0");
void WINAPI port_game_D3DDevice_Release(void)
{
	port_calls_close();
	port_second_end();
	port_D3DDevice_Release();
}

PORT_CALL_NAMED(D3DDevice_SetVerticalBlankCallback, "_D3DDevice_SetVerticalBlankCallback@4");
void WINAPI port_game_D3DDevice_SetVerticalBlankCallback(port_d3dvblankcallback callback)
{
	port_D3DDevice_SetVerticalBlankCallback(callback);
}

/* (it reads the header it is given and nothing else) */
PORT_CALL_NAMED(D3DSurface_GetDesc, "_D3DSurface_GetDesc@8");
void WINAPI port_game_D3DSurface_GetDesc(struct D3DSurface *surface, D3DSURFACE_DESC *description)
{
	if (!port_calls_open)
		port_calls_sync();
	port_D3DSurface_GetDesc(surface, description);
}
