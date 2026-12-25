/* Sets up the depth range that a view is drawn in. */

#ifndef RENDER_DEPTH_LAYER_H
#define RENDER_DEPTH_LAYER_H

#include "base_definitions.h"

struct s_render_depth_layer;
struct s_transparent_queue_item;

/* The queue holds transparent items for sorting before they are drawn. */
struct s_transparent_queue_state
{
    long count;
    dword first_draw_index;
    s_transparent_queue_item *records;
    void *buffer;
    byte is_depth_layer_active;
    bool available;
    byte unknown12[2];
};

/* Starts a layer with an empty transparent queue and always returns true. */
bool __fastcall depth_range_apply_parameters(s_render_depth_layer const *parameters);

#endif
