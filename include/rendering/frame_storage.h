/* g_frame_storage holds the view that the renderer draws now: its camera and projection, fog, screen flash
   and exposure. A frame here is one view, such as one player's part of a split screen.
   view_stack_activate_frame fills it from the stack of saved views (saved_frames_storage.h). */

#ifndef FRAME_STORAGE_H
#define FRAME_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum
{
	k_frame_storage_bytes = 0x298,
	k_frame_projection_reals = 48,
	k_frame_rotation_reals = 9,
	k_small_view_size = 128 /* Width and height in pixels of a view in _view_mode_small. */
};

/* Where the renderer draws a view. Every view of the game uses _view_mode_screen. Nothing requests the
   other two modes. */
enum e_view_mode
{
	_view_mode_screen = 0,
	_view_mode_screen_copy = 1,  /* into _render_target_screen_copy, without interface */
	_view_mode_small = 2,  /* k_small_view_size pixels square, in one pass without the interface,
	                         lens flares, bloom or depth blur. Scenario screen effects have their own checks. */
};

/* How screen_flash_draw combines the flash color with the picture. */
enum e_screen_flash_blend
{
	_screen_flash_off = 0,
	_screen_flash_alpha = 1,
	_screen_flash_subtract = 2,
	_screen_flash_maximum = 3,  /* Takes the larger value in each color channel. */
	_screen_flash_minimum = 4,  /* Takes the smaller value in each color channel. */
	_screen_flash_invert = 5,
	_screen_flash_tint = 6,
};

struct s_exposure_state;

/* The active frame's copy of s_camera_storage. The rectangle gives the original viewport in pixels. */
struct s_frame_camera
{
	point3f position;
	vector3f forward;
	vector3f up;
	bool unused24;
	byte padding_after_unused24[3];
	real angle; /* Vertical field of view in radians. */
	real scale; /* Field of view ratio used to scale distances for rendering. */
	short top;
	short left;
	short bottom;
	short right;
	short_rectangle2d safe_area; /* In pixels. It sets the center and vertical span of the camera's clip bounds. */
	real near_distance; /* Clip distances are in world units. Zero selects the camera's near clip plane. */
	real far_distance;
	byte near_clip_plane_and_crop[0x74 - 0x48]; /* Also holds the optional pixel offset. */
};

CHECK_SIZE(s_frame_camera, 0x74);

/* view_stack_activate_frame copies an s_saved_frame_view here. The camera rectangle also has
   an unsigned view. The projection starts with the world-to-camera matrix. Its inverse,
   camera_to_world, takes points back to world space. The four view edges follow.
   The remaining 18 values hold a 4 by 4 projection matrix and the horizontal and vertical
   screen scales (projection_storage.h). */
struct s_frame_storage
{
	union
	{
		byte data[k_frame_storage_bytes];
		struct
		{
			short index; /* Player view 0 to 3, or NONE for the shared overlay and menu scenes.
			   Whole frames drawn by a callback or for the interface alone leave this at zero. */
			short mode; /* e_view_mode */
			word unused_view_word; /* Copied from the saved view and never read. */
			byte unused_view_flag;  /* Every view leaves this flag clear. */
			byte scaled; /* Requests viewport scaling. The screen copy stays full size. */
			byte target_clear_settings[0x10]; /* clears_target through clear_color in s_saved_frame_view. */
			union
			{
				s_frame_camera camera;
				struct
				{
					byte camera_before_rectangle[0x30]; /* Start of camera through scale. */
					word top;
					word left;
					word bottom;
					word right;
				};
			};
			union
			{
				real projection[k_frame_projection_reals];
				struct
				{
					transform4x3f world_to_camera;
					union
					{
						transform4x3f camera_to_world;
						struct
						{
							real camera_to_world_scale;
							real rotation[k_frame_rotation_reals];
						};
					};
					/* Edges of the view one unit ahead of the camera. */
					real view_left_edge;
					real view_right_edge;
					real view_bottom_edge;
					real view_top_edge;
					real projection_matrix[4][4]; /* Rows in the order written by view_compute_projection_matrices. */
					point2f screen_scale; /* Pixels per world unit at a depth of one. */
				};
			};

			/* The active copy of s_fog_state (fog_state.h). It holds the colors of the layers and of the
			   plane fog as vectors and the sheet distances as a pair of bounds. Sheets are fog textures that
			   drift across the view. */
			long fog_mode; /* e_fog_mode in fog_state.h */
			color3f background_color;
			byte is_sky_visible;
			byte covers_sky; /* Fog is drawn over the visible sky. */
			byte far_clip_settings[0xa]; /* Includes the far clip distance and its enable flag. */
			vector3f first_layer_color;
			real first_layer_amount;
			real first_layer_start;
			real first_layer_end;
			vector3f second_layer_color;
			real second_layer_amount;
			real second_layer_start;
			real second_layer_end;
			vector3f third_layer_color;
			real third_layer_amount;
			color3f flat_color; /* Flat fog over the view. */
			real flat_amount;
			long sheets_tag_index;
			color3f sheet_color;
			color3f secondary_sheet_color;
			real minimum_sheet_amount;
			real maximum_sheet_amount;
			real_bounds sheet_distances; /* Start and end distances of the sheets. */
			byte sheet_order_and_plane_tag[8]; /* draws_sheets_early and plane_tag_index in s_fog_state. */
			vector3f plane_color;
			real plane_amount;
			real plane_full_distance;
			real plane_full_depth;
			byte plane_fade_and_blend[0x22c - 0x204]; /* From fade_start_distance to plane_blend_weight. */
			real gamma_weight;
			real brightness_threshold;
			real bloom_strength;
			real target_gamma;
			dword fog_flags; /* What the viewer's cluster turns off: fog layers (fog_records.h) and, with 0x10, the water. */
			plane3f plane; /* The surface of fog below a plane. A cluster blend can use the BSP plane even
			   without a plane tag. Without a BSP plane, whole-cluster fog and blends use the view direction
			   as the plane normal. Both can set has_plane even without a physical surface. */
			bool has_plane;
			byte padding_after_has_plane[3];
			real plane_distance; /* Signed distance from the viewer, negative inside the fog. */
			real plane_viewer_depth; /* 0 at or above the plane, 1 at full depth.
			   Returns to 0 when a distance layer takes over the plane fog. */
			real plane_start_distance;
			byte draws_layers_with_plane;
			byte padding_after_draws_layers_with_plane[3];
			real layers_fraction;
			real first_layer_priority;

			bool sets_fog;
			byte padding_after_sets_fog[3];
			/* The flash has a blend mode (e_screen_flash_blend), strength and color. */
			long flash_blend_mode;
			real flash_amount;
			color4f flash_color;
			byte unused_after_flash_color[8]; /* The first four bytes are cleared and never read. */
			/* The view can have no exposure state, in which case this pointer is NULL. */
			s_exposure_state *exposure;
			byte unused_effect_flag_and_padding[4]; /* The first byte holds unused_effect_flag. */
		};
	};
};

CHECK_OFFSET(s_frame_storage, world_to_camera, 0x8c);
CHECK_LAYOUT(offsetof(s_frame_storage, camera) == 0x18 &&
	offsetof(s_frame_storage, camera.angle) == 0x40 &&
	offsetof(s_frame_storage, top) == 0x48 &&
	offsetof(s_frame_storage, projection) == 0x8c &&
	offsetof(s_frame_storage, camera_to_world) == 0xc0 &&
	offsetof(s_frame_storage, rotation) == 0xc4 &&
	offsetof(s_frame_storage, view_left_edge) == 0xf4 &&
	offsetof(s_frame_storage, projection_matrix) == 0x104 &&
	offsetof(s_frame_storage, screen_scale) == 0x144 &&
	offsetof(s_frame_storage, fog_mode) == 0x14c &&
	offsetof(s_frame_storage, sheets_tag_index) == 0x1b8 &&
	offsetof(s_frame_storage, secondary_sheet_color) == 0x1c8 &&
	offsetof(s_frame_storage, sheet_distances) == 0x1dc &&
	offsetof(s_frame_storage, gamma_weight) == 0x22c &&
	offsetof(s_frame_storage, fog_flags) == 0x23c &&
	offsetof(s_frame_storage, plane) == 0x240 &&
	offsetof(s_frame_storage, has_plane) == 0x250 &&
	offsetof(s_frame_storage, plane_distance) == 0x254 &&
	offsetof(s_frame_storage, plane_start_distance) == 0x25c &&
	offsetof(s_frame_storage, sets_fog) == 0x26c &&
	offsetof(s_frame_storage, flash_color) == 0x278 &&
	offsetof(s_frame_storage, unused_after_flash_color) == 0x288 &&
	offsetof(s_frame_storage, exposure) == 0x290 &&
	sizeof(s_frame_storage) == k_frame_storage_bytes);

extern s_frame_storage g_frame_storage;

#endif
