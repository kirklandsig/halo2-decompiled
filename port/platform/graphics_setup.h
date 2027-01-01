/* port: the console's graphics device as the game uses it (second part):
   creating, resetting and presenting the device, back buffers and the
   depth surface, surface descriptions, the viewport, the gamma ramp,
   creating textures and palettes, and the cube, volume and palette locks.
   Included by graphics_device.h (the first part); the calls are implemented in
   port/graphics.

   Every value and field offset below was read from the game's own
   compiled code (the game function that shows it is named beside it). Where the game's
   build folds a value away (the call is inline, or the library ignores
   the argument), the value is the port's own choice and says so. Calls
   whose result the game never reads are declared void. */
#ifndef PORT_GRAPHICS_SETUP_H
#define PORT_GRAPHICS_SETUP_H

/* ---- formats (render_device_create_basic stores these in the presentation block) ---- */
#define D3DFMT_A8R8G8B8 6                    /* the back buffer's */
#define D3DFMT_D24S8 0x2a                    /* the depth buffer's; render_device_configure
                                                adds one for the other depth format */

/* ---- the presentation block, 0x44 bytes: render_device_create_basic and
   render_device_configure clear 0x11 words of it and fill these fields; the words
   neither of them writes are padding named for their offsets ---- */
typedef struct port_d3dpresent_parameters
{
	UINT BackBufferWidth;                 /* +0x00: 640 (render_device_create_basic) */
	UINT BackBufferHeight;                /* +0x04: 480 */
	D3DFORMAT BackBufferFormat;           /* +0x08 */
	DWORD port_unused0c;
	DWORD port_unused10;
	DWORD SwapEffect;                     /* +0x14: render_device_configure's mode switch */
	DWORD port_unused18;
	BOOL Windowed;                        /* +0x1c */
	BOOL EnableAutoDepthStencil;          /* +0x20 */
	D3DFORMAT AutoDepthStencilFormat;     /* +0x24 */
	DWORD Flags;                          /* +0x28 */
	UINT FullScreen_RefreshRateInHz;      /* +0x2c: the settings' rate */
	UINT FullScreen_PresentationInterval; /* +0x30 */
	DWORD port_unused34[4];
} D3DPRESENT_PARAMETERS;

/* presentation flags (render_device_create_basic: 1, then 0x11 for a wide screen, then
   ORed with 0x40 for a progressive one) */
#define D3DPRESENTFLAG_LOCKABLE_BACKBUFFER 0x1
#define D3DPRESENTFLAG_WIDESCREEN 0x10
#define D3DPRESENTFLAG_PROGRESSIVE 0x40

/* swap effects (render_device_configure: mode 0 stores 2 with the immediate
   interval, the other modes 1) */
#define D3DSWAPEFFECT_DISCARD 1
#define D3DSWAPEFFECT_FLIP 2

/* presentation interval: render_device_create_basic stores 0x80000000, and
   render_device_configure can add it to an interval of 1 or 2 */
#define D3DPRESENT_INTERVAL_IMMEDIATE 0x80000000

/* ---- creating the device ---- */

/* the device type: the game's build passes only the behavior flags, the
   presentation block and the result's address (render_device_create_basic calls with
   0x40 in a register), so the type's value is folded away; the value here
   is the port's own */
typedef enum port_d3ddevtype
{
	D3DDEVTYPE_HAL = 1
} port_d3ddevtype;

#define D3DCREATE_HARDWARE_VERTEXPROCESSING 0x40   /* render_device_create_basic */

/* the back buffer kind: the game's back buffer reads are inline and fold
   it away (frame_buffers_create); the value is the port's own */
enum
{
	D3DBACKBUFFER_TYPE_MONO = 0
};

/* ---- a surface's description, 0x1c bytes: bitmap_from_surface reads the
   format +0 and the width and height +0x14 and +0x18, screen_overlay_draw the
   byte size +0xc, and both frames end at +0x1c ---- */
typedef struct port_d3dsurface_desc
{
	D3DFORMAT Format;   /* +0x00 */
	DWORD port_unused04;
	DWORD port_unused08;
	UINT Size;          /* +0x0c */
	DWORD port_unused10;
	UINT Width;         /* +0x14 */
	UINT Height;        /* +0x18 */
} D3DSURFACE_DESC;

/* ---- the viewport, 0x18 bytes: render_target_clear_full_screen stores X 0, Y 0, width
   640, height 480 and the two depths 0.0 and 1.0 in this order, and
   copies six words for the saved one ---- */
typedef struct port_d3dviewport8
{
	DWORD X;       /* +0x00 */
	DWORD Y;       /* +0x04 */
	DWORD Width;   /* +0x08 */
	DWORD Height;  /* +0x0c */
	float MinZ;    /* +0x10 */
	float MaxZ;    /* +0x14 */
} D3DVIEWPORT8;

/* ---- the gamma ramp, 0x300 bytes: frame_apply_parameters stores each step's
   value at +i, +0x100 + i and +0x200 + i in the order red, green, blue,
   and compares and copies 0xc0 words ---- */
typedef struct port_d3dgammaramp
{
	BYTE red[256];
	BYTE green[256];
	BYTE blue[256];
} D3DGAMMARAMP;

/* ---- a locked box: the game reads only the bits (placeholder_textures_create, whose
   inline lock keeps the other outputs in separate words) ---- */
typedef struct port_d3dlocked_box
{
	PORT_ADDRESS(void *) pBits;
} D3DLOCKED_BOX;

/* ---- creating textures and palettes ---- */

/* the resource type: texture_create_2d, texture_build_cubemap and texture_build_volume
   write the same header (common word 0x1040001) for all three, and the
   type reaches the format encoder only as two flags (cube, volume), so its
   values are folded away; these are the port's own */
typedef enum port_d3dresourcetype
{
	D3DRTYPE_TEXTURE = 1,       /* in the order the game's source first uses them */
	D3DRTYPE_CUBETEXTURE = 2,
	D3DRTYPE_VOLUMETEXTURE = 3
} port_d3dresourcetype;

/* The size that D3DDevice_CreatePalette2 takes. A palette has 256 >> size
   colors, so 0 is 256 colors and 3, the largest size, is 32.
   The 0 comes from lightmap_palettes_load: its inline header fill writes the common
   word 0x30001 for it, which holds only the resource type (3, in the bits
   screen_overlay_draw masks with 0x70000) and a count of 1, so the size adds
   no bit: 0 */
#define D3DPALETTE_256 0

#ifdef __cplusplus
extern "C" {
#endif

/* CreateDevice writes the device pointer to *device, or NULL on failure.
   The game compiles these calls out of line. Of the six arguments to
   CreateDevice it passes only the flags, the presentation block and
   the address of the result. Reset and SetViewport take one each. */
void WINAPI Direct3D_CreateDevice(UINT adapter, port_d3ddevtype type, void *window, DWORD flags,
	D3DPRESENT_PARAMETERS *parameters, PORT_ADDRESS(struct D3DDevice *) *device);
void WINAPI D3DDevice_Reset(D3DPRESENT_PARAMETERS *parameters);
void WINAPI D3DDevice_SetViewport(D3DVIEWPORT8 const *viewport);
struct D3DPalette *WINAPI D3DDevice_CreatePalette2(D3DPALETTESIZE size);

/* GetBackBuffer and GetBackBuffer2 give the caller the back buffer for
   index 0 and the front buffer for index -1. GetDepthStencilSurface gives
   the caller the depth surface. All three give NULL if the surface is
   missing. Each adds a reference to the surface it gives the caller.
   The caller releases that reference with D3DResource_Release.
   CreateTexture2 returns NULL on failure.
   The calls below are inline in the game's build. */
void WINAPI D3DDevice_Release(void);
void WINAPI D3DDevice_GetViewport(D3DVIEWPORT8 *viewport);
void WINAPI D3DDevice_SetGammaRamp(DWORD flags, D3DGAMMARAMP const *ramp);
/* the flag frame_apply_parameters passes with its ramp: of the single bits, only 2
   gives back retail's bytes there (the inline call uploads the ramp at
   once). The port copies the ramp at once, applies it at presentation and ignores the flags. */
#define D3DSGR_IMMEDIATE 2
void WINAPI D3DDevice_GetBackBuffer(int index, DWORD type, PORT_ADDRESS(struct D3DSurface *) *out);
struct D3DSurface *WINAPI D3DDevice_GetBackBuffer2(int index);
void WINAPI D3DDevice_GetDepthStencilSurface(PORT_ADDRESS(struct D3DSurface *) *out);
void WINAPI D3DSurface_GetDesc(struct D3DSurface *surface, D3DSURFACE_DESC *description);
struct D3DTexture *WINAPI D3DDevice_CreateTexture2(UINT width, UINT height, UINT depth, UINT levels, DWORD usage,
	D3DFORMAT format, port_d3dresourcetype type);
void WINAPI D3DCubeTexture_LockRect(struct D3DCubeTexture *texture, D3DCUBEMAP_FACES face, UINT level,
	D3DLOCKED_RECT *locked, void const *rectangle, DWORD flags);
void WINAPI D3DCubeTexture_UnlockRect(struct D3DCubeTexture *texture, D3DCUBEMAP_FACES face, UINT level);
void WINAPI D3DVolumeTexture_LockBox(struct D3DVolumeTexture *texture, UINT level, D3DLOCKED_BOX *locked,
	void const *box, DWORD flags);
void WINAPI D3DVolumeTexture_UnlockBox(struct D3DVolumeTexture *texture, UINT level);
D3DCOLOR *WINAPI D3DPalette_Lock2(struct D3DPalette *palette, DWORD flags);
void WINAPI D3DPalette_Unlock(struct D3DPalette *palette);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus

inline void D3DDevice::GetBackBuffer(int index, DWORD type, PORT_ADDRESS(struct D3DSurface *) *out)
{
	D3DDevice_GetBackBuffer(index, type, out);
}

/* render_device_show_blank_frame's release through the device pointer compiles to the
   same inline release as D3DDevice_Release (render_device_dispose) */
inline void D3DDevice::Release()
{
	D3DDevice_Release();
}

#endif

/* the interface form of the clear: view_stack_pop's build calls the plain
   clear with the other six arguments, so this forwards to it */
static inline void IDirect3DDevice8_Clear(struct D3DDevice *device, DWORD count, void const *rectangles, DWORD flags,
	D3DCOLOR color, float z, DWORD stencil)
{
	(void)device;
	D3DDevice_Clear(count, rectangles, flags, color, z, stencil);
}

#endif
