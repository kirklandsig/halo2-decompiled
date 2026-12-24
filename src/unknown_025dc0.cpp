// @flags /O2 /Ob1 /arch:SSE /Gr
/* UNKNOWN_025DC0.CPP: sets the two pass flags and runs their passes.

The file is built /Ob1. Retail keeps this body out of line at both of its
sites (the `call 0x25dc0` at 0x2c156 and 0x2c1cb in 0x2bcd0), where the same
142 bytes in an /Ob2 file are expanded at the second, whose first flag is a
constant false. */

#include "render_state_cache.h"
#include "frame_storage.h"
#include <xtl.h>

typedef bool (__stdcall *t_34770_begin)(long);
typedef bool (__stdcall *t_34770_vertex)(long, real const *, real const *, real *, long);
typedef void (__stdcall *t_34770_end)(long);
void function_34420(t_34770_begin begin, real const *bounds, t_34770_vertex vertex, t_34770_end end, long user);
bool __stdcall function_26880(void *context);
bool __stdcall function_26ca0(long mode, real const *bounds, real const *t, real *out, long unused);
bool __stdcall function_26e50(void *context);
bool __stdcall function_27520(long mode, real const *bounds, real const *t, real *out, long unused);
bool __stdcall function_276d0(void *context);
bool __stdcall function_27960(long mode, real const *bounds, real const *t, real *out, long unused);
extern byte g_5093fd, g_5093fe;
#if !GAME_BUILD // an entry of the render state table in the whole game (render_state_cache.h)
extern dword g_4b8344;
#endif

// @retail 0x25dc0
void function_25dc0(bool first, bool second)
{
    if (g_4857b8 != NONE && g_4857b8 != 0 && g_4857d8 > 0.0f)
    {
        g_5093fd = first;
        g_5093fe = second;
        if (first)
        {
            function_34420((t_34770_begin)function_26880, NULL, function_26ca0, NULL, 0);
            function_34420((t_34770_begin)function_26e50, NULL, function_27520, NULL, 0);
        }
        else if (second)
            function_34420((t_34770_begin)function_276d0, NULL, function_27960, NULL, 0);
    }
    g_4b8344 = 0;
    D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
}
