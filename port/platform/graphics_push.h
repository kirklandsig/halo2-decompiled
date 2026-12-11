/* port: the console's graphics device as the game uses it (third part):
   the push buffer the game writes into directly, the callbacks it queues
   there, the vertical blank callback, depth clip planes, vertex shader
   inputs, the shader constant mode, and the device's own state tables the
   game reads and writes by name. Included by graphics_device.h (the first
   part); declarations only (the implementation comes later: the port
   provides the device pointer and the state tables as plain data).

   Every value below was read from the game's own compiled code (the
   matched function named beside it). Where the game's build folds a value
   away, the value is the port's own choice and says so. */
#ifndef PORT_GRAPHICS_PUSH_H
#define PORT_GRAPHICS_PUSH_H

/* ---- push buffer words ---- */

/* a method word: the count from bit 18 up, added to the method's address
   (function_23ed30 builds 0x1a00 + slot * 16 with a count of 4 as
   (slot + 0x101a0) << 4, an add; function_1ed70 writes 0x41964 for one
   word at 0x1964) */
#define D3DPUSH_ENCODE(method, count) ((DWORD)((((DWORD)(count)) << 18) + (DWORD)(method)))

/* the begin/end method: function_1ef70 writes 0x417fc, one word */
#define D3DPUSH_SET_BEGIN_END 0x17fc

/* the inline vertex array method and its no-increment flag: function_23ed30
   writes 0x40201818 for eight words; the method sits below the count
   (bit 18), so the top bit is the flag */
#define D3DPUSH_INLINE_ARRAY 0x1818
#define D3DPUSH_NOINCREMENT_FLAG 0x40000000

/* ---- the device object and its state tables ---- */

#ifdef __cplusplus
extern "C" {
#endif

/* the device: the game reads its push pointer +0, the push limit +4 and
   its flag word +8 as dwords (function_1ef70, function_1ed70), and casts
   it to its own view of the device (function_015d00); kept untyped here,
   since game files declare that view differently */
extern void *D3D__pDevice;

/* the state tables' sizes, so that the port's definitions and any
   stand-in for them have one size: room for every render state the game
   names (the highest is D3DRS_DXT1NOISEENABLE, 0x9f; 0x100 is the port's
   own round figure), and the four texture stages the game sets textures on
   (function_1cf80 loops over stages 0 to 3) */
#define PORT_RENDER_STATE_COUNT 0x100
#define PORT_TEXTURE_STAGES 4

/* the render state table: a dword per state, indexed by the render state
   (function_4fe20 clears D3DRS_ALPHATESTENABLE's at +0xf0) */
extern DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];

/* the texture state table: a row of 32 dwords per stage (function_4fe20
   clears stage 0's D3DTSS_COLORSIGN at +0x28 and D3DTSS_ALPHAKILL's at +0x2c;
   the highest texture state the game names is D3DTSS_COLORKEYCOLOR, 0x1e) */
extern DWORD D3D__TextureState[PORT_TEXTURE_STAGES][32];

/* the dirty flags: stage 0's texture state is bit 0 (function_4fe20 ORs 1
   in for it) */
extern DWORD D3D__DirtyFlags;
#define D3DDIRTYFLAG_TEXTURE_STATE_0 0x1

/* the simple render states' method words, indexed by the render state:
   a constant table the game's build folds (function_4fe20 passes 0x40300
   for D3DRS_ALPHATESTENABLE's entry) */
extern DWORD const D3DSIMPLERENDERSTATEENCODE[PORT_RENDER_STATE_COUNT];

#ifdef __cplusplus
}
#endif

/* ---- values ---- */

/* the depth buffer's w mode: function_12560 sets the z enable to 2 */
#define D3DZB_USEW 2

/* the shader constant mode: function_12560 passes 0x11 for the two
   together, the only use; the split between the two bits is the port's
   own */
#define D3DSCM_192CONSTANTS 0x1
#define D3DSCM_NORESERVEDCONSTANTS 0x10

/* the depth clip planes: the call is inline (function_13450 stores the
   near and far planes at the device's +0x1c10 and +0x1c14 and sets bit 1
   of its +0x1c18 word), so the flag's value is folded away; the port uses
   that bit's value, 2 */
#define D3DSDCP_SET_VERTEXPROGRAM_PLANES 0x2

/* a push buffer callback: the game's is a cdecl function taking the
   context word it queued (function_24970, queued by function_245c0), so
   the type says __cdecl (the port's clang would make it a fast call) */
typedef void (__cdecl *D3DCALLBACK)(DWORD context);

/* the callback kind: the insert is inline (function_245c0 writes the
   function and the context at method 0x1d8c, then two fixed method
   words), and this is the only kind the game queues, so its value is
   folded away; the value is the port's own */
typedef enum port_d3dcallbacktype
{
	D3DCALLBACK_WRITE = 1
} port_d3dcallbacktype;

/* what the vertical blank callback gets: the game reads only the word +4
   (function_14280 compares it with the one it saw last) */
typedef struct port_d3dvblankdata
{
	DWORD port_unused00;
	DWORD port_value04;
} D3DVBLANKDATA;

/* a C call: the game's main_vblank_callback is __cdecl (unknown_12b070.cpp) */
typedef void (__cdecl *port_d3dvblankcallback)(D3DVBLANKDATA *data);

/* the vertex shader input descriptions: the game only passes its own
   buffers to the calls below, cast to these, and never reads them */
typedef struct port_d3dvertexattributeformat D3DVERTEXATTRIBUTEFORMAT;
typedef struct port_d3dstream_input D3DSTREAM_INPUT;

#ifdef __cplusplus
extern "C" {
#endif

/* out of line in the game's build (argument counts as there) */
DWORD *WINAPI D3DDevice_MakeSpace(void);
DWORD *WINAPI D3DDevice_BeginPush(DWORD count);
void WINAPI D3DDevice_SetRenderState_Simple(DWORD method, DWORD value);
void WINAPI D3DDevice_SetVertexShaderConstantNotInline(int address, void const *data, DWORD count);
void WINAPI D3DDevice_SelectVertexShaderDirect(D3DVERTEXATTRIBUTEFORMAT *attributes, DWORD address);

/* inline in the game's build */
/* the push buffer's size and its segment size: function_12560 passes
   0x100000 and 0x8000, stored as two words; the second is the one the
   game reads back as the device's push segment size (function_1ef70) */
void WINAPI Direct3D_SetPushBufferSize(DWORD size, DWORD segment_size);
void WINAPI D3DDevice_EndPush(DWORD *push);
void WINAPI D3DDevice_InsertCallback(port_d3dcallbacktype type, D3DCALLBACK callback, DWORD context);
void WINAPI D3DDevice_SetVerticalBlankCallback(port_d3dvblankcallback callback);
void WINAPI D3DDevice_SetDepthClipPlanes(float near_plane, float far_plane, DWORD flags);
void WINAPI D3DDevice_SetIndices(struct D3DResource *indices, UINT base);
void WINAPI D3DDevice_SetVertexShaderInputDirect(D3DVERTEXATTRIBUTEFORMAT *attributes, UINT stream_count,
	D3DSTREAM_INPUT *streams);

#ifdef __cplusplus
}
#endif

#endif
