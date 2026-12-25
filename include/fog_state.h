/* Steps in working out the fog of a view, after the fogs of the clusters are blended: keeping the values
   in their ranges, the effect of how deep the viewer is in the plane fog, and the choice of how to draw
   it all. */

#ifndef FOG_STATE_H
#define FOG_STATE_H

struct s_fog_state;
union point3f;
struct s_fog_plane_view;

/* Limits the colors, amounts and distances of the fog sheets, and clears them if they do not show. */
void __fastcall fog_state_validate_sheets(s_fog_state *fog);

/* Mode 0 has no fog, 1 uses either or both of the first two layers, 2 uses the third alone and 3 uses
   plane fog. */
long __fastcall fog_state_choose_mode(s_fog_state *fog);

/* Clears the fogs that the flags switch off (bit 0 the first layer, bit 1 the second, bit 2 the plane fog)
   and limits the colors, amounts and distances of the others. */
void __fastcall fog_state_validate_layers(s_fog_state *fog);

/* Depth blends the sheet settings and mixes plane fog with the third layer. */
void __fastcall fog_state_blend_by_plane_depth(
	point3f const *point, long cluster_index, s_fog_plane_view *fog, bool force);

#endif
