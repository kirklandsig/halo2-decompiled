/* port/graphics/graphics_target_internal.h: what graphics_target.c (the targets and the clear) and
   graphics_target_draw.c (the draws) share. */
#ifndef PORT_GRAPHICS_TARGET_INTERNAL_H
#define PORT_GRAPHICS_TARGET_INTERNAL_H

#include "graphics_target.h"

/* a swizzled 32-bit colour target, which port_target_describe does not take; 0 for any other surface */
int port_swizzled_describe(struct D3DPixelContainer const *surface, struct port_target *out);
/* Open supplies a target in row order for a software draw or clear. It returns 0 if allocation fails.
   Pair each successful open with a close to copy the rows back in swizzled order. Either copy may be queued. */
int port_swizzled_open(struct port_target const *swizzled, struct port_target *rows);
void port_swizzled_close(struct port_target const *swizzled, struct port_target const *rows);
/* a draw (clear 0) or a clear (1) counted under the swizzled target's shape, for the notes */
void port_swizzled_count(struct port_target const *swizzled, int clear);
/* Clip the viewport to the target. The right edge x1 and bottom edge y1 are exclusive. */
void port_viewport_rectangle(struct port_target const *target, DWORD *x0, DWORD *y0, DWORD *x1, DWORD *y1);

#endif
