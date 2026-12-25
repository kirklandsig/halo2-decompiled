/* Scripts use hs_lightmap_request_vertex_colors to request a cluster's baked vertex colors from the
   geometry cache. */

#ifndef LIGHTMAP_COLOR_REQUEST_H
#define LIGHTMAP_COLOR_REQUEST_H

/* Requests for other structures or invalid clusters have no effect. If the block is already loaded, the
   request marks it as recently used. */
void __fastcall lightmap_request_vertex_colors(short bsp_index, long cluster_index);

#endif
