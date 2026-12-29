/* A moving object leaves a ribbon of points behind each matching marker. The contrail tag controls
   how often points appear, how they move and how their width and color change with age.
   s_contrail_datum is a contrail in play, s_contrail_point_datum one of its points and
   s_contrail_definition the tag. Start at contrails_advance_frame for the update each frame.
   For ribbon orientation, endpoint visibility and shader settings, start at
   contrails_queue_all_ribbons in contrail_rendering.cpp. */

#ifndef CONTRAIL_POINTS_H
#define CONTRAIL_POINTS_H

#include "base_definitions.h"

#include "object_queries.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum
{
	k_contrail_limit = 256,
	k_contrail_point_limit = 1024,
	k_contrail_ribbon_limit = 4,  /* one for each marker with the attachment's name */
};

/* In flags of s_contrail_point_datum */
enum
{
	k_contrail_point_is_new_flag = 1,  /* and has not moved yet */
	k_contrail_point_changes_state_flag = 2,  /* from state_index to the next one */
	k_contrail_point_is_over_flag = 4,  /* last state ended, an expired tail can still finish a segment */
};

/* In s_contrail_shader, by the field that holds them */
enum
{
	k_contrail_has_bright_core_flag = 2,  /* in combiner_flags: white where the bitmap is bright */

	/* in sampler_flags */
	k_contrail_unsmoothed_flag = 1,
	k_contrail_clamps_u_flag = 2,
	k_contrail_clamps_v_flag = 4,
};

/* Which parts of a ribbon fade out by the angle they are seen at: angle_fade_mode of s_contrail_shader */
enum
{
	_contrail_fades_edge_on = 1,
	_contrail_fades_face_on = 2,
};

/* In render_flags of s_contrail_definition */
enum
{
	k_contrail_newest_point_is_visible_flag = 1,  /* otherwise clear its alpha on ribbons longer than two points */
	k_contrail_oldest_point_is_visible_flag = 2,  /* otherwise clear its alpha even on a two-point ribbon */
	k_contrail_bends_angle_fade_flag = 0x40,  /* along _transition_curve_fourth_root (curve_tables.h) */
	k_contrail_without_object_tint_flag = 0x80,
};

/* The values that the scale of the contrail multiplies: scale_flags and scroll_scale_flags of s_contrail_definition */
enum
{
	_contrail_scales_velocity_bit = 1,  /* the lowest velocity, and the next bit for the range */

	k_contrail_scales_point_rate_flag = 1,
	k_contrail_scales_cone_flag = 8,
	k_contrail_scales_inherited_velocity_flag = 0x10,
	k_contrail_scales_frame_rate_flag = 0x20,
	k_contrail_scales_u_step_flag = 0x40,
	k_contrail_scales_v_width_flag = 0x80,

	/* in scroll_scale_flags */
	k_contrail_scales_u_scroll_flag = 1,
	k_contrail_scales_v_scroll_flag = 2,
};

/* How a ribbon lies in space */
enum e_contrail_mode
{
	_contrail_upright = 0,
	_contrail_flat = 1,
	_contrail_flat_second = 2,  /* Same vertices as _contrail_flat. The world renderer skips this mode. */
	_contrail_faces_camera = 4,
};

/* What the scale of the point changes in a state: flags of s_contrail_point_state. For the two durations the next
   bit is for the width of the range. */
enum
{
	_contrail_state_scales_duration_bit = 0,
	_contrail_state_scales_transition_bit = 2,

	k_contrail_state_scales_width_flag = 0x10,
	/* With this flag the point's scale blends lower to upper. Without it the color is upper.
	   During a transition the current state's flag controls the colors of both states. */
	k_contrail_state_scales_color_flag = 0x20,
};

struct s_record_pool;

/* One attachment in g_contrails. The named object function controls emission and scale. */
struct s_contrail_datum
{
	short salt;
	union
	{
		word flags;
		struct
		{
			word is_emitting : 1;
			word : 15;
		};
	};
	long tag_index;
	long object_index; /* NONE after detachment */
	short attachment_index; /* index into the object definition's attachments */
	byte unknown0e[2];
	long scale_function_name;
	real scale;
	short sequence_index;
	short frame_index;
	real u; /* u and v are scrolling texture offsets */
	real v;
	real point_delay; /* seconds until the next emission */
	real frame_time; /* seconds into the current bitmap frame */
	real attachment_update_time; /* seconds already passed to contrail_update this frame */
	short point_count[k_contrail_ribbon_limit];
	long point_indices[k_contrail_ribbon_limit]; /* newest point of each ribbon, NONE if empty */
};
CHECK_SIZE(s_contrail_datum, 0x48);
CHECK_OFFSET(s_contrail_datum, flags, 2);
CHECK_OFFSET(s_contrail_datum, tag_index, 4);
CHECK_OFFSET(s_contrail_datum, sequence_index, 0x18);
CHECK_OFFSET(s_contrail_datum, frame_index, 0x1a);

/* An element of g_contrail_points. state_time advances by state_rate per second.
   A state or transition ends when state_time exceeds 1 or state_rate is zero.
   next_index leads to the next older point, or NONE at the tail. */
struct s_contrail_point_datum
{
	short salt;
	byte flags;  /* k_contrail_point_ */
	char state_index; /* NONE until the first update */
	real state_time;
	real state_rate;
	real scale; /* sampled at emission, interpolated from the newest point's scale to the contrail's current scale */
	byte unknown10[4];
	s_location location;
	point3f position;
	vector3f velocity;
	long next_index;
};
CHECK_SIZE(s_contrail_point_datum, 0x38);

/* The object supplies one s_attachment_definition per attachment. Contrails read the tint as a signed index. */
struct s_contrail_attachment
{
	dword group;  /* the kind of tag that tag_index names */
	long tag_index;
	long marker_name;
	short tint_index; /* selects the object's current tint, NONE or an invalid index leaves RGB unchanged */
	byte unknown0e[2];
	long function_name; /* controls contrail scale */
	long second_function_name; /* only effects use the second function */
};
CHECK_SIZE(s_contrail_attachment, 0x18);
CHECK_OFFSET(s_contrail_attachment, marker_name, 8);
CHECK_OFFSET(s_contrail_attachment, tint_index, 0xc);
CHECK_OFFSET(s_contrail_attachment, function_name, 0x10);

/* The contrail tag supplies the sampler, blending and angle fade for all its ribbons. */
struct s_contrail_shader
{
	byte unknown00[0x24];
	short mode; /* contrail_set_shader handles mode 1 */
	byte unknown26[2];
	byte combiner_flags;
	byte unknown29;
	short blend_mode;  /* e_render_blend_mode in render_pass_states.h */
	short angle_fade_mode;  /* _contrail_fades_edge_on or _contrail_fades_face_on, zero for no fading */
	byte sampler_flags;
	byte unknown2f;
};
CHECK_SIZE(s_contrail_shader, 0x30);
CHECK_OFFSET(s_contrail_shader, mode, 0x24);
CHECK_OFFSET(s_contrail_shader, combiner_flags, 0x28);
CHECK_OFFSET(s_contrail_shader, blend_mode, 0x2a);
CHECK_OFFSET(s_contrail_shader, angle_fade_mode, 0x2c);
CHECK_OFFSET(s_contrail_shader, sampler_flags, 0x2e);

/* The contrail tag. The widths and steps of u and v are in texture coordinates. */
struct s_contrail_definition
{
	word render_flags;  /* k_contrail_newest_point_is_visible_flag and the flags listed with it */
	union
	{
		word flags;  /* k_contrail_scales_ */
		struct
		{
			byte scale_flags;
			byte scroll_scale_flags;
		};
	};
	real point_rate;  /* per second */
	real velocity_lower; /* launch speed range in world units per second */
	real velocity_upper;
	real cone_angle; /* maximum deviation from marker forward, in radians */
	real inherited_velocity; /* multiplier on the root object's linear velocity */
	short mode;  /* e_contrail_mode */
	byte unknown1a[2];
	real u_step;  /* from point to point */
	real v_width; /* across the ribbon */
	real u_scroll_rate; /* u and v scroll in texture coordinates per second */
	real v_scroll_rate;
	real frame_rate; /* bitmap frames per second */
	byte unknown30[4];
	long bitmap_index;
	short sequence_first;
	short sequence_count;
	s_contrail_shader shader;
	byte unknown6c[0xe8 - 0x6c];
	long state_count;
	struct s_contrail_point_state *states;
};
CHECK_SIZE(s_contrail_definition, 0xf0);
CHECK_OFFSET(s_contrail_definition, bitmap_index, 0x34);
CHECK_OFFSET(s_contrail_definition, shader, 0x3c);
CHECK_OFFSET(s_contrail_definition, states, 0xec);

/* A state that each point passes through as it ages. The point picks a random duration for this state and
   another for the transition to the next, each from its own range in seconds. */
struct s_contrail_point_state
{
	real duration_lower;
	real duration_upper;
	real transition_lower;
	real transition_upper;
	dword physics_group_tag;
	long physics_tag_index; /* NONE leaves the point in place */
	real width; /* full width in world units */
	color4f lower;
	color4f upper;
	dword flags;  /* k_contrail_state_scales_ */
};
CHECK_SIZE(s_contrail_point_state, 0x40);

extern s_record_pool *g_contrail_points;
extern s_record_pool *g_contrails;

/* Allocates both pools in game state memory. */
void contrails_pools_allocate(void);

/* Drops both pool pointers. The game state owns their memory. */
void contrails_pools_forget(void);

/* Empties the pools and marks them as usable for a new map. */
void contrails_pools_make_valid(void);

/* Marks the pools as unusable when a map ends. */
void contrails_pools_make_invalid(void);

/* Removes every point, and every contrail that no object holds any more. The others go on without points. */
void __fastcall contrails_delete_all(void);

/* Finds each point's leaf and cluster again after another part of the level loads.
   Points with no previous cluster keep their saved location. */
void contrails_update_locations(void);

/* Returns a new contrail index and requests the first points if active. Returns NONE for a missing tag or
   bitmap or a full contrail pool. attachment_index selects the entry that names the markers to follow. */
long __fastcall contrail_create_for_attachment(long object_index, short attachment_index, long tag_index);

/* Updates a contrail at its attachment for dt seconds and records that time for the frame update.
   An emitting contrail requests at least one point per marker. It skips markers that coincide
   with their newest point. Detaching stops emission and leaves the existing points to age. */
void __fastcall contrail_update(long contrail_index, bool detach, real dt);

/* Advances all contrails by one frame of dt seconds. Adds points, ages and moves them, and scrolls and
   animates the bitmap. When the object's function switches a contrail on or off, it requests one point
   per marker at scale zero. That point tapers the ribbon, but only in states that have
   k_contrail_state_scales_width_flag. During a blend each state applies its own width flag.
   A full pool can leave the point out.
   Detaching adds no such point. Emission and the aging of existing points use the full dt.
   New points enter their first state at time zero and stay in place for this update.
   Scrolling and bitmap animation need a positive scroll rate and use only the time left after
   attachment updates. Detached contrails disappear when all ribbons are empty. */
void __fastcall contrails_advance_frame(real dt);

/* Empties every ribbon without releasing the contrail itself. */
void __fastcall contrail_delete_points(long contrail_index);

#endif
