/* Scripts use hs_lightmap_request_vertex_colors to request a cluster's baked vertex colors from the
   geometry cache. */

#ifndef LIGHTMAP_COLOR_REQUEST_H
#define LIGHTMAP_COLOR_REQUEST_H

/* Requests the block with the cluster's baked vertex colors from the geometry cache. A block that is already
   there is marked as recently used. The request counts only for the loaded structure, which must have a lightmap.
   A cluster index outside the lightmap's resource array has no effect. */
void __fastcall lightmap_request_vertex_colors(short bsp_index, long cluster_index);

#endif
