/* Scripts use hs_lightmap_request_vertex_colors to request a cluster's baked vertex colors from the
   geometry cache. */

#ifndef LIGHTMAP_COLOR_REQUEST_H
#define LIGHTMAP_COLOR_REQUEST_H

/* Only the loaded structure is considered. It must have a lightmap. A cluster index outside the lightmap's
   resource array has no effect. A block already in the cache is marked as recently used. */
void __fastcall lightmap_request_vertex_colors(short bsp_index, long cluster_index);

#endif
