// @flags /O2 /Ob1 /arch:SSE /Gr
/* UNKNOWN_013450.CPP: depth range setup */

#include "unknown_11c920.h"
#include "globals.h"
#include "frame_storage.h"
#include "depth_parameters_storage.h"
#include <xtl.h>

struct s_cache_record;
struct s_cache_record_state
{
    long count;
    dword unknown04;
    s_cache_record *records;
    void *buffer;
    byte unknown10;
    bool available;
    byte unknown12[2];
};

extern s_cache_record_state g_4b6280;
extern real g_485adc, g_485ae0;
extern long g_4858b8;
extern bool g_485a74;

void function_14bc0(short index, short element, bool use_depth);
void function_14ac0(void);
void function_0222d0(D3DRENDERSTATETYPE state, dword value);

// Also defines g_4b893c (nothing else defines it). An earlier build of this body padded matched 0x14ac0 (LTCG stack
// alignment: a 'push ecx' here, 0x14ac0's frame 0x30 -> 0x34); that no longer happens since tools/build.py holds
// the SDK's viewport and clear calls outside the link's alignment plan (LIBRARY_OUTSIDE).
real g_4b893c;

/* stores a depth-buffer value, clamped to the buffer's range. Retail treats the two plane globals as globals whose
   address is taken: it keeps the far plane's store ahead of the mode read and loads both planes ahead of the device's
   stores in the inlined depth-clip call, which this helper's pointer gives. */
static inline void depth_value_store(real *value, real depth)
{
    if (depth < 0.0f) depth = 0.0f;
    else if (depth > 16777215.0f) depth = 16777215.0f;
    *value = depth;
}

// @retail 0x13450
bool function_13450(s_depth_parameters_13450 const *parameters)
{
    g_4850c4 = *parameters;
    g_485a74 = false;
    depth_value_store(&g_485adc, (1.0f / g_485ad4.hi) * g_485ad4.lo * 16777215.0f);
    depth_value_store(&g_485ae0, (1.0f / g_485ad4.hi) * g_485ad4.hi * 16777215.0f);
    if (parameters->mode == 1 || parameters->mode == 2)
    {
        if (parameters->mode == 1)
        {
            depth_value_store(&g_485adc, parameters->distance * (1.0f / g_485ad4.hi) * 16777215.0f);
        }
        else if (parameters->mode == 2)
        {
            depth_value_store(&g_485ae0, parameters->distance * (1.0f / g_485ad4.hi) * 16777215.0f);
            g_4858b8 = 18;
            function_14bc0(18, 0, true);
            if (g_485607 && !g_4858b8) function_14ac0();
            D3DDevice_Clear(0, 0, 0xf3, 0, 1.0f, 0);
        }
    }
    D3DDevice_SetDepthClipPlanes(g_485adc, g_485ae0, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
    function_0222d0(D3DRS_DEPTHCLIPCONTROL, 0);
    g_4b6280.count = 0;
    g_4b6280.unknown04 = 0;
    g_4b6280.unknown10 = true;
    g_4b6280.available = true;
    g_4b893c = 0.0f;
    return true;
}
