/* port: the console's graphics device as the game uses it (first part):
   render and texture-stage states, primitive types, blend, compare,
   stencil, cull, address, filter and fill values, colors, the resource
   headers (resources, pixel containers, textures, surfaces, palettes),
   the pixel shader definition and the device calls the game makes most.
   This header is part of the platform layer's xtl.h and d3d8.h.
   A few game files include d3d8.h directly.

   Start at "the calls" for the C functions that port/graphics implements.
   The D3DDevice class below them shows how the game's C++ member calls
   reach those functions. The preceding sections give the state numbers,
   values and resource layouts that the calls use.

   The values and field offsets below come from the game's own compiled
   code. A name beside a value is the game function that shows it. Some device
   state calls are inline in the game's build (they store into the state
   tables and the push buffer directly), so the state numbers are the
   indices the game's code stores at; the port implements them as calls.
   Argument counts of the calls that stay out of line follow the game's
   build. Where the game never reads a call's result, it is declared void.
   The second and third parts (graphics_setup.h and graphics_push.h,
   included at the end) hold the rest of the platform layer's graphics
   declarations. The game declares some D3D names itself. */
#ifndef PORT_GRAPHICS_DEVICE_H
#define PORT_GRAPHICS_DEVICE_H

#include "system_types.h"

typedef DWORD D3DCOLOR;
typedef DWORD D3DFORMAT;         /* the game casts entries from its long table */
typedef DWORD D3DPALETTESIZE;    /* likewise (device_palette_new) */
typedef DWORD D3DCUBEMAP_FACES;  /* placeholder_textures_create casts its face number */
typedef DWORD D3DTEXTUREFILTERTYPE;

/* ---- render states: the index each is stored at in the device's render
   state table (or the game's own copy of it, g_render_state_cache) ---- */
typedef enum port_d3drenderstatetype
{
	D3DRS_PSFINALCOMBINERCONSTANT0 = 0x2b,  /* shader_submit_changed_pixel_constants */
	D3DRS_PSFINALCOMBINERCONSTANT1 = 0x2c,  /* shader_submit_changed_pixel_constants */
	D3DRS_ZFUNC = 0x39,                     /* weather_particles_render */
	D3DRS_ALPHAFUNC = 0x3a,                 /* weather_particles_render */
	D3DRS_ALPHABLENDENABLE = 0x3b,          /* render_filter_depth_of_field */
	D3DRS_ALPHATESTENABLE = 0x3c,           /* weather_particles_render */
	D3DRS_ALPHAREF = 0x3d,                  /* weather_particles_render */
	D3DRS_SRCBLEND = 0x3e,                  /* render_filter_depth_of_field */
	D3DRS_DESTBLEND = 0x3f,                 /* render_filter_depth_of_field */
	D3DRS_ZWRITEENABLE = 0x40,              /* weather_particles_render */
	D3DRS_COLORWRITEENABLE = 0x43,
	D3DRS_STENCILZFAIL = 0x44,              /* render_state_set_stencil_mode, case 5 */
	D3DRS_STENCILPASS = 0x45,
	D3DRS_STENCILFUNC = 0x46,
	D3DRS_STENCILREF = 0x47,
	D3DRS_STENCILMASK = 0x48,
	D3DRS_STENCILWRITEMASK = 0x49,
	D3DRS_BLENDOP = 0x4a,                   /* render_filter_depth_of_field */
	D3DRS_BLENDCOLOR = 0x4b,                /* render_filter_depth_of_field */
	D3DRS_POLYGONOFFSETZSLOPESCALE = 0x4d,  /* visible_part_apply_shader: the slope */
	D3DRS_POLYGONOFFSETZOFFSET = 0x4e,      /* visible_part_apply_shader: the offset */
	D3DRS_SOLIDOFFSETENABLE = 0x51,
	D3DRS_DEPTHCLIPCONTROL = 0x52,
	D3DRS_STIPPLEENABLE = 0x53,
	/* render_device_initialize stores 1, 0 and 1 for these three in this order */
	D3DRS_FOGENABLE = 0x5c,
	D3DRS_LIGHTING = 0x66,
	D3DRS_SPECULARENABLE = 0x67,
	/* weather_particles_render stores TRUE, TRUE, 0, 0 and the scale for these five;
	   the scale fixes C, and the two pairs follow the source order */
	D3DRS_POINTSPRITEENABLE = 0x76,
	D3DRS_POINTSCALEENABLE = 0x77,
	D3DRS_POINTSCALE_A = 0x78,
	D3DRS_POINTSCALE_B = 0x79,
	D3DRS_POINTSCALE_C = 0x7a,
	D3DRS_FOGCOLOR = 0x8a,
	D3DRS_FILLMODE = 0x8b,
	D3DRS_TWOSIDEDLIGHTING = 0x8d,
	D3DRS_ZENABLE = 0x8f,
	D3DRS_STENCILENABLE = 0x90,
	D3DRS_STENCILFAIL = 0x91,
	/* device_state_write_cached sends 0x92 and 0x96 to the setters that
	   shader_pass_set calls for these two */
	D3DRS_FRONTFACE = 0x92,
	D3DRS_CULLMODE = 0x93,
	D3DRS_ZBIAS = 0x95,
	D3DRS_LOGICOP = 0x96,
	D3DRS_MULTISAMPLEMODE = 0x9a,           /* also in the game's own table of states */
	D3DRS_SHADOWFUNC = 0x9c,                /* also in the game's own table of states */
	D3DRS_LINEWIDTH = 0x9d,
	D3DRS_SAMPLEALPHA = 0x9e,
	D3DRS_DXT1NOISEENABLE = 0x9f
} D3DRENDERSTATETYPE;

/* ---- texture-stage states: the index in each stage's 32-entry row of the
   device's texture state table (shader_state_apply_samplers stores each of an entry's
   fields at its own index; water_set_ripple_matrices passes the bump matrix) ---- */
typedef enum port_d3dtexturestagestatetype
{
	D3DTSS_ADDRESSU = 0,
	D3DTSS_ADDRESSV = 1,
	D3DTSS_ADDRESSW = 2,
	D3DTSS_MAGFILTER = 3,
	D3DTSS_MINFILTER = 4,
	D3DTSS_MIPFILTER = 5,
	D3DTSS_MIPMAPLODBIAS = 6,
	D3DTSS_MAXMIPLEVEL = 7,
	D3DTSS_MAXANISOTROPY = 8,
	D3DTSS_COLORKEYOP = 9,
	D3DTSS_COLORSIGN = 0xa,
	D3DTSS_ALPHAKILL = 0xb,
	D3DTSS_BUMPENVMAT00 = 0x16,
	D3DTSS_BUMPENVMAT01 = 0x17,
	D3DTSS_BUMPENVMAT11 = 0x18,
	D3DTSS_BUMPENVMAT10 = 0x19,
	D3DTSS_BUMPENVLSCALE = 0x1a,            /* scale and offset of the brightness */
	D3DTSS_BUMPENVLOFFSET = 0x1b,
	D3DTSS_TEXCOORDINDEX = 0x1c,
	D3DTSS_BORDERCOLOR = 0x1d,
	D3DTSS_COLORKEYCOLOR = 0x1e
} D3DTEXTURESTAGESTATETYPE;

/* ---- primitive types (immediate_primitive_begin's begin values, weather_particles_render,
   and the values pushed for the draw calls) ---- */
typedef enum port_d3dprimitivetype
{
	D3DPT_POINTLIST = 1,
	D3DPT_LINELIST = 2,
	D3DPT_LINESTRIP = 4,
	D3DPT_TRIANGLELIST = 5,
	D3DPT_TRIANGLESTRIP = 6,
	D3DPT_TRIANGLEFAN = 7,
	D3DPT_QUADLIST = 8
} D3DPRIMITIVETYPE;

/* ---- state values ---- */
#define D3DBLEND_ONE 1                          /* screen_transition_distort_begin */
#define D3DBLEND_SRCALPHA 0x302                 /* weather_particles_render */
#define D3DBLEND_INVSRCALPHA 0x303              /* weather_particles_render */
#define D3DBLEND_CONSTANTCOLOR 0x8001           /* fog_flat_begin */
#define D3DBLEND_CONSTANTALPHA 0x8003           /* render_filter_depth_of_field */
#define D3DBLEND_INVCONSTANTALPHA 0x8004        /* render_filter_depth_of_field */
#define D3DBLENDOP_ADD 0x8006                   /* render_filter_depth_of_field */
#define D3DCMP_EQUAL 0x202                      /* render_state_set_stencil_mode */
#define D3DCMP_LESSEQUAL 0x203                  /* weather_particles_render */
#define D3DCMP_GREATER 0x204                    /* screen_quad_draw_textures: 0x204 for use_depth and depth < 0 */
#define D3DCMP_NOTEQUAL 0x205                   /* render_state_set_stencil_mode */
#define D3DCMP_GREATEREQUAL 0x206               /* weather_particles_render */
#define D3DCMP_ALWAYS 0x207                     /* render_state_set_stencil_mode */
#define D3DSTENCILOP_KEEP 0x1e00                /* render_state_set_stencil_mode */
#define D3DSTENCILOP_REPLACE 0x1e01             /* render_state_set_stencil_mode */
#define D3DCULL_CW 0x900                        /* cloth_draw_pass: 0x901 - 1 */
#define D3DCULL_CCW 0x901                       /* cloth_draw_pass */
#define D3DTADDRESS_WRAP 1                      /* texture_stage_set_sampler_flags */
#define D3DTADDRESS_CLAMP 3                     /* render_filter_depth_of_field */
#define D3DTADDRESS_BORDER 4                    /* texture_stage_set_sampler_flags */
#define D3DTEXF_NONE 0                          /* render_filter_depth_of_field */
#define D3DTEXF_POINT 1                         /* texture_stage_set_sampler_flags */
#define D3DTEXF_LINEAR 2                        /* texture_stage_set_sampler_flags */
#define D3DFILL_SOLID 0x1b02                    /* water_draw_visibility_quad */
#define D3DLOCK_NOOVERWRITE 0x20                /* bitmap_lock_pixels */

/* Packs a color into a word: alpha in the top byte, then red, green and
   blue. The three-argument form sets alpha to 0xff.
   exposure_curve_build shows that form: 0xff in the top byte, the middle
   argument in bits 8-15 and the outer two in bits 16-23 and 0-7. Those two
   are equal there, so the port chooses that the first goes high. */
#define D3DCOLOR_ARGB(a, r, g, b) \
	((D3DCOLOR)((((DWORD)(a) & 0xff) << 24) | (((DWORD)(r) & 0xff) << 16) | (((DWORD)(g) & 0xff) << 8) | ((DWORD)(b) & 0xff)))
#define D3DCOLOR_XRGB(r, g, b) D3DCOLOR_ARGB(0xff, r, g, b)

/* Two values for the index of the SetVertexData calls, which names a vertex
   data register. The position is register 0 (shadow_draw_ground_quad writes
   its data at the same place as register 9's, 9 * 16 lower), and the
   vertex itself is -1 (screen_grid_draw tests for -1). Both write the
   position, and that ends the vertex. */
#define D3DVSDE_POSITION 0
#define D3DVSDE_VERTEX (-1)

/* ---- resource headers ---- */

/* a resource: the common word +0, the data address +4 (the game reads a
   palette's +4 as its colors, lightmap_palette_get_color) and the lock word +8; a
   palette is a bare resource, 0xc bytes (the palette array's stride) */
#define PORT_D3DRESOURCE_WORDS DWORD Common; DWORD Data; DWORD Lock;
struct D3DResource
{
	PORT_D3DRESOURCE_WORDS

#ifdef __cplusplus
	/* the game also asks a resource itself (resource->IsBusy() > 0).
	   The port waits as needed and returns FALSE. */
	inline BOOL IsBusy();
	inline void BlockUntilNotBusy();
#endif
};

struct port_d3dlocked_rect;

#ifdef __cplusplus

/* adds the format +0xc and the size +0x10: 0x14 bytes (frame_buffers_create
   allocates texture headers of 0x14 bytes and fills these five) */
struct D3DPixelContainer : D3DResource
{
	DWORD Format;
	DWORD Size;
};

struct D3DBaseTexture : D3DPixelContainer
{
};

struct D3DTexture : D3DBaseTexture
{
	/* the game also locks a texture through itself (bink_decode_frame) */
	inline void LockRect(UINT level, struct port_d3dlocked_rect *locked, void const *rectangle, DWORD flags);
};

struct D3DCubeTexture : D3DBaseTexture
{
};

struct D3DVolumeTexture : D3DBaseTexture
{
};

/* a surface adds its parent +0x14: 0x18 bytes (small_render_targets_create fills all
   six of g_render_shadow_map_color_surface; the game only ever stores null there) */
struct D3DSurface : D3DPixelContainer
{
	PORT_ADDRESS(void *) Parent;
};

struct D3DPalette : D3DResource
{
};

#else

/* C (the port's own device code, port/graphics): the same headers with
   the base's words spelled out, at the same offsets */
#define PORT_D3DPIXELCONTAINER_WORDS PORT_D3DRESOURCE_WORDS DWORD Format; DWORD Size;
struct D3DPixelContainer { PORT_D3DPIXELCONTAINER_WORDS };
struct D3DBaseTexture { PORT_D3DPIXELCONTAINER_WORDS };
struct D3DTexture { PORT_D3DPIXELCONTAINER_WORDS };
struct D3DCubeTexture { PORT_D3DPIXELCONTAINER_WORDS };
struct D3DVolumeTexture { PORT_D3DPIXELCONTAINER_WORDS };
struct D3DSurface { PORT_D3DPIXELCONTAINER_WORDS PORT_ADDRESS(void *) Parent; };
struct D3DPalette { PORT_D3DRESOURCE_WORDS };
#undef PORT_D3DPIXELCONTAINER_WORDS

#endif
#undef PORT_D3DRESOURCE_WORDS

/* the game passes D3DPalette and D3DBaseTexture where these are taken */
typedef struct D3DPalette IDirect3DPalette8;
typedef struct D3DBaseTexture IDirect3DBaseTexture8;

/* a locked rectangle: the game reads only its bits and its pitch; its
   inline locks write them through separate pointers, and bink_decode_frame's
   frame keeps the bits word just below the pitch word, the order used here */
typedef struct port_d3dlocked_rect
{
	PORT_ADDRESS(void *) pBits;
	int Pitch;
} D3DLOCKED_RECT;

/* ---- the pixel shader definition, 0xf0 bytes: water_draw_visibility_quad fills a
   local one field by field and the game's global one (g_render_pixel_shader_definition) is that
   long; the offsets are where those stores land (and where the game's
   distinctive constants for each field are stored in g_render_pixel_shader_definition) ---- */
typedef struct port_d3dpixelshaderdef
{
	DWORD PSAlphaInputs[8];           /* +0x00 */
	DWORD PSFinalCombinerInputsABCD;  /* +0x20 */
	DWORD PSFinalCombinerInputsEFG;   /* +0x24 */
	DWORD PSConstant0[8];             /* +0x28 */
	DWORD PSConstant1[8];             /* +0x48 */
	DWORD PSAlphaOutputs[8];          /* +0x68 */
	DWORD PSRGBInputs[8];             /* +0x88 */
	DWORD PSCompareMode;              /* +0xa8 */
	DWORD PSFinalCombinerConstant0;   /* +0xac, decal_layer_set_render_state */
	DWORD PSFinalCombinerConstant1;   /* +0xb0, shader_state_build_combiners */
	DWORD PSRGBOutputs[8];            /* +0xb4 */
	DWORD PSCombinerCount;            /* +0xd4 */
	DWORD PSTextureModes;             /* +0xd8 */
	DWORD PSDotMapping;               /* +0xdc */
	DWORD PSInputTexture;             /* +0xe0 */
	DWORD PSC0Mapping;                /* +0xe4 */
	DWORD PSC1Mapping;                /* +0xe8 */
	DWORD PSFinalCombinerConstants;   /* +0xec */
} D3DPIXELSHADERDEF;

/* one combiner stage's four inputs packed a byte each, the first in the top
   byte: depth_ramp_set_pixel_shader stores 0x209140 for (input, 0x20, 0x91, 0x40), the
   input ORed in above it, as its own hand-packed words beside it do */
#define PS_COMBINERINPUTS(a, b, c, d) \
	((DWORD)((((DWORD)(a)) << 24) | (((DWORD)(b)) << 16) | (((DWORD)(c)) << 8) | ((DWORD)(d))))

/* ---- the calls ---- */

#ifdef __cplusplus
extern "C" {
#endif

/* The calls that the game's build has out of line (argument counts as there).
   - The SetVertexData calls write one vertex data register between Begin and
     End or before a stream draw. The two-value forms set the other two
     values to 0 and 1.
   - DrawVertices and DrawIndexedVertices count vertices, not primitives.
     The indices are 16-bit numbers.
   - SetTexture, SetPalette and SetStipple keep the address they are given.
     They add no reference. A stipple pattern must stay valid.
   - EndVisibilityTest and GetVisibilityTestResult return S_OK, or E_FAIL
     for an index past the device's table. */
void WINAPI D3DDevice_Begin(D3DPRIMITIVETYPE primitive);
void WINAPI D3DDevice_End(void);
void WINAPI D3DDevice_Clear(DWORD count, void const *rectangles, DWORD flags, D3DCOLOR color, float z, DWORD stencil);
void WINAPI D3DDevice_DrawVertices(D3DPRIMITIVETYPE primitive, UINT start, UINT count);
void WINAPI D3DDevice_DrawIndexedVertices(D3DPRIMITIVETYPE primitive, UINT count, void const *indices);
void WINAPI D3DDevice_SetVertexData2f(int index, float a, float b);
void WINAPI D3DDevice_SetVertexData2s(int index, short a, short b);
void WINAPI D3DDevice_SetVertexData4f(int index, float a, float b, float c, float d);
void WINAPI D3DDevice_SetVertexData4ub(int index, BYTE a, BYTE b, BYTE c, BYTE d);
void WINAPI D3DDevice_SetVertexDataColor(int index, D3DCOLOR color);
void WINAPI D3DDevice_SetPalette(DWORD stage, struct D3DPalette *palette);
void WINAPI D3DDevice_SetTexture(DWORD stage, struct D3DBaseTexture *texture);
void WINAPI D3DDevice_SetRenderTarget(struct D3DSurface *target, struct D3DSurface *depth);
void WINAPI D3DDevice_SetRenderTargetFast(struct D3DSurface *target, struct D3DSurface *depth, DWORD flags);
void WINAPI D3DDevice_SetScissors(DWORD count, BOOL exclusive, void const *rectangles);
void WINAPI D3DDevice_SetPixelShader(DWORD handle);
void WINAPI D3DDevice_SetStipple(DWORD *pattern);
void WINAPI D3DDevice_SetShaderConstantMode(DWORD mode);
void WINAPI D3DDevice_SetFlickerFilter(DWORD filter);
void WINAPI D3DDevice_SetSoftDisplayFilter(BOOL enable);
void WINAPI D3DDevice_SetBackBufferScale(float x, float y);
void WINAPI D3DDevice_LoadVertexShaderProgram(DWORD const *program, DWORD address);
void WINAPI D3DDevice_PersistDisplay(void);
void WINAPI D3DDevice_Swap(DWORD flags);
void WINAPI D3DDevice_SetRenderState_ZEnable(DWORD value);
void WINAPI D3DResource_Release(struct D3DResource *resource);
BOOL WINAPI D3DResource_IsBusy(struct D3DResource *resource);
HRESULT WINAPI D3DDevice_EndVisibilityTest(DWORD index);
HRESULT WINAPI D3DDevice_GetVisibilityTestResult(DWORD index, UINT *pixels, ULONGLONG *frame_number);

/* The calls that are inline in the game's build, except for
   D3DDevice_SetRenderStateNotInline.
   - The two SetVertexShaderConstant calls copy count vectors of four floats
     to the constants from address on. Addresses run from -96 to 95.
   - D3DDevice_IsBusy waits for queued software draws. It gives no answer.
   - The LockRect calls write a null pBits if the level is missing. */
void WINAPI D3DDevice_SetRenderState(D3DRENDERSTATETYPE state, DWORD value);
void WINAPI D3DDevice_SetRenderStateNotInline(D3DRENDERSTATETYPE state, DWORD value);
void WINAPI D3DDevice_GetRenderState(D3DRENDERSTATETYPE state, DWORD *value);
void WINAPI D3DDevice_SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE state, DWORD value);
void WINAPI D3DDevice_GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE state, DWORD *value);
void WINAPI D3DDevice_SetPixelShaderProgram(D3DPIXELSHADERDEF const *program);
void WINAPI D3DDevice_SetVertexShaderConstant(int address, void const *data, DWORD count);
void WINAPI D3DDevice_SetVertexShaderConstantFast(int address, void const *data, DWORD count);
void WINAPI D3DDevice_KickPushBuffer(void);
void WINAPI D3DDevice_IsBusy(void);
void WINAPI D3DDevice_FlushVertexCache(void);
void WINAPI D3DResource_Register(struct D3DResource *resource, void *data);
void WINAPI D3DResource_BlockUntilNotBusy(struct D3DResource *resource);
void WINAPI D3DTexture_LockRect(struct D3DTexture *texture, UINT level, D3DLOCKED_RECT *locked, void const *rectangle,
	DWORD flags);
void WINAPI D3DTexture_UnlockRect(struct D3DTexture *texture, UINT level);
void WINAPI D3DTexture_Register(struct D3DTexture *texture, void *data);
struct D3DSurface *WINAPI D3DTexture_GetSurfaceLevel2(struct D3DTexture *texture, UINT level);
void WINAPI D3DSurface_LockRect(struct D3DSurface *surface, D3DLOCKED_RECT *locked, void const *rectangle, DWORD flags);
void WINAPI D3DSurface_UnlockRect(struct D3DSurface *surface);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus

inline BOOL D3DResource::IsBusy() { return D3DResource_IsBusy(this); }
inline void D3DResource::BlockUntilNotBusy() { D3DResource_BlockUntilNotBusy(this); }

inline void D3DTexture::LockRect(UINT level, D3DLOCKED_RECT *locked, void const *rectangle, DWORD flags)
{
	D3DTexture_LockRect(this, level, locked, rectangle, flags);
}

/* the device: the game also writes its calls as members of this class
   (D3DDevice::Begin and so on); each forwards to the call above */
struct D3DDevice
{
	static void Begin(D3DPRIMITIVETYPE primitive) { D3DDevice_Begin(primitive); }
	static void End() { D3DDevice_End(); }
	static void Clear(DWORD count, void const *rectangles, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
	{
		D3DDevice_Clear(count, rectangles, flags, color, z, stencil);
	}
	static void SetRenderState(D3DRENDERSTATETYPE state, DWORD value) { D3DDevice_SetRenderState(state, value); }
	static void SetVertexData2f(int index, float a, float b) { D3DDevice_SetVertexData2f(index, a, b); }
	static void SetVertexData2s(int index, short a, short b) { D3DDevice_SetVertexData2s(index, a, b); }
	static void SetVertexData4f(int index, float a, float b, float c, float d)
	{
		D3DDevice_SetVertexData4f(index, a, b, c, d);
	}
	static void SetVertexDataColor(int index, D3DCOLOR color) { D3DDevice_SetVertexDataColor(index, color); }
	/* the pixel program (the member form interface_quad_draw uses,
	   render_device.cpp; combiner_program_set calls the plain form) */
	static void SetPixelShaderProgram(D3DPIXELSHADERDEF const *program) { D3DDevice_SetPixelShaderProgram(program); }
	/* defined in graphics_setup.h, beside the calls they forward to (the
	   game also calls Release through its device pointer, render_device_show_blank_frame) */
	static void GetBackBuffer(int index, DWORD type, PORT_ADDRESS(struct D3DSurface *) *out);
	static void Release();
};

#else

/* C: the device stays opaque (the game reaches it only through the calls
   and D3D__pDevice) */
struct D3DDevice;

#endif

/* the second and third parts: creating and presenting the device, surfaces,
   locks, viewport and gamma; the push buffer and the device's own state */
#include "graphics_setup.h"
#include "graphics_push.h"

#endif
