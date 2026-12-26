/* port/graphics/graphics.h: the graphics device's shared headers for C tests and host code in other folders.
   Game files do not include this header. Device files include only the headers they use.

   graphics_core.h        the device object, the video memory, the resources, the device's state
   graphics_test_calls.h  what the device counts, and what else its tests ask it (graphics_core.h includes it)
   graphics_vertex.h      the vertex stage and the vertex streams
   graphics_raster.h      triangles: put together, cut, culled, and drawn in software
   graphics_pixel.h       the software pixel stage: samplers, a draw's state, its counts
   graphics_target.h      colour targets, depth buffers, the frame
   graphics_shader.h      the backend's shaders: a draw's shape, what it hands them
   graphics_vulkan.h      the Vulkan backend as the device calls it
   graphics_shapes.h      the shapes made ahead of their first draw, and the files that keep them
   graphics_frames.h      which presented frames are drawn
   graphics_visibility.h  the visibility tests
   graphics_time.h        where a frame's time goes, and the log's line for a slow one
   graphics_passed.h      what the game sets and the device does not carry out */
#ifndef PORT_GRAPHICS_H
#define PORT_GRAPHICS_H

#include "graphics_core.h"
#include "graphics_vertex.h"
#include "graphics_raster.h"
#include "graphics_pixel.h"
#include "graphics_target.h"
#include "graphics_shader.h"
#include "graphics_vulkan.h"
#include "graphics_shapes.h"
#include "graphics_frames.h"
#include "graphics_visibility.h"
#include "graphics_time.h"
#include "graphics_passed.h"

#endif
