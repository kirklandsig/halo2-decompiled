/* The contrails, the ribbons that attachments of moving objects draw behind them. */

#ifndef CONTRAIL_POINTS_H
#define CONTRAIL_POINTS_H

#include "base_definitions.h"

#include "object_queries.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_record_pool;

enum
{
	k_contrail_limit = 256,
	k_contrail_point_limit = 1024,
	k_contrail_ribbon_limit = 4,  /* one for each marker with the attachment's name */
};

/* An element of g_contrails. scale is the value of the object's function named scale_function_name, which also
   switches the contrail on. point_indices has the newest point of each ribbon, u and v the scrolling of the
   texture, and attachment_update_time the seconds already passed to contrail_update this frame. */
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
	long object_index;
	short marker_index;
	byte unknown0e[2];
	long scale_function_name;
	real scale;
	short sequence_index;
	short frame_index;
	real u;
	real v;
	real point_delay;
	real frame_time;
	real attachment_update_time;
	short point_count[k_contrail_ribbon_limit];
	long point_indices[k_contrail_ribbon_limit];
};

enum
{
	k_contrail_point_is_new_flag = 1,  /* and has not moved yet */
	k_contrail_point_changes_state_flag = 2,  /* from state_index to the next one */
	k_contrail_point_is_over_flag = 4,  /* so is its last state */
};

/* An element of g_contrail_points. state_time advances by state_rate per second.
   A state or transition ends when state_time exceeds 1 or state_rate is zero.
   next_index is the point added before this one. */
struct s_contrail_point_datum
{
	short salt;
	byte flags;  /* k_contrail_point_ */
	char state_index;
	real state_time;
	real state_rate;
	real scale;
	byte unknown10[4];
	s_location location;
	point3f position;
	vector3f velocity;
	long next_index;
};

/* An attachment of an object, as far as a contrail needs it */
struct s_contrail_object_marker
{
	byte unknown00[8];
	long marker_name;
	short tint_color_index;
	byte unknown0e[2];
	long scale_function_name;
	byte unknown14[4];
};

enum
{
	k_contrail_has_bright_core_flag = 2,  /* in combiner_flags: white where the bitmap is bright */

	/* in sampler_flags */
	k_contrail_unsmoothed_flag = 1,
	k_contrail_clamps_u_flag = 2,
	k_contrail_clamps_v_flag = 4,
};

/* Which parts of a ribbon fade out by the angle they are seen at */
enum
{
	_contrail_fades_edge_on = 1,
	_contrail_fades_face_on = 2,
};

struct s_contrail_shader
{
	byte unknown00[0x24];
	short mode;
	byte unknown26[2];
	byte combiner_flags;
	byte unknown29;
	short blend_mode;
	short angle_fade_mode;  /* or 0 */
	byte sampler_flags;
	byte unknown2f;
};

enum
{
	k_contrail_newest_point_is_visible_flag = 1,  /* otherwise the ribbon fades out toward it */
	k_contrail_oldest_point_is_visible_flag = 2,
	k_contrail_bends_angle_fade_flag = 0x40,  /* along a curve */
	k_contrail_without_object_tint_flag = 0x80,
};

/* The values that the scale of the contrail multiplies */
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
	_contrail_flat_second = 2,  /* the same */
	_contrail_faces_camera = 4,
};

/* The contrail tag. The widths and steps of u and v are in texture coordinates. */
struct s_contrail_definition
{
	word render_flags;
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
	real velocity_lower;
	real velocity_upper;
	real cone_angle;
	real inherited_velocity;
	short mode;  /* e_contrail_mode */
	byte unknown1a[2];
	real u_step, v_width;  /* from point to point, and across the ribbon */
	real u_scroll_rate;
	real v_scroll_rate;
	real frame_rate;
	byte unknown30[4];
	long bitmap_index;
	short sequence_first;
	short sequence_count;
	s_contrail_shader shader;
	byte unknown6c[0xe8 - 0x6c];
	long state_count;
	struct s_contrail_point_state *states;
};

/* What the scale of the point changes in a state. For the two durations the next bit is for the width of the range. */
enum
{
	_contrail_state_scales_duration_bit = 0,
	_contrail_state_scales_transition_bit = 2,

	k_contrail_state_scales_width_flag = 0x10,
	k_contrail_state_scales_color_flag = 0x20,  /* from lower to upper */
};

/* A state of the points: how long it lasts and how long the change to the next one takes, in seconds, each
   at random from a range. */
struct s_contrail_point_state
{
	real duration_lower;
	real duration_upper;
	real transition_lower;
	real transition_upper;
	dword physics_group_tag;
	long physics_tag_index;
	real width;
	color4f lower, upper;
	dword flags;
};

CHECK_SIZE(s_contrail_datum, 0x48);
CHECK_OFFSET(s_contrail_datum, flags, 2);
CHECK_OFFSET(s_contrail_datum, tag_index, 4);
CHECK_OFFSET(s_contrail_datum, sequence_index, 0x18);
CHECK_OFFSET(s_contrail_datum, frame_index, 0x1a);
CHECK_SIZE(s_contrail_object_marker, 0x18);
CHECK_OFFSET(s_contrail_object_marker, marker_name, 8);
CHECK_OFFSET(s_contrail_object_marker, tint_color_index, 0xc);
CHECK_OFFSET(s_contrail_object_marker, scale_function_name, 0x10);
CHECK_SIZE(s_contrail_shader, 0x30);
CHECK_OFFSET(s_contrail_shader, mode, 0x24);
CHECK_OFFSET(s_contrail_shader, combiner_flags, 0x28);
CHECK_OFFSET(s_contrail_shader, blend_mode, 0x2a);
CHECK_OFFSET(s_contrail_shader, angle_fade_mode, 0x2c);
CHECK_OFFSET(s_contrail_shader, sampler_flags, 0x2e);
CHECK_SIZE(s_contrail_definition, 0xf0);
CHECK_OFFSET(s_contrail_definition, bitmap_index, 0x34);
CHECK_OFFSET(s_contrail_definition, shader, 0x3c);
CHECK_SIZE(s_contrail_point_datum, 0x38);
CHECK_SIZE(s_contrail_point_state, 0x40);
CHECK_OFFSET(s_contrail_definition, states, 0xec);

/* Allocates the pools of the contrails and of their points. */
void contrails_pools_allocate(void);

/* Forgets the pools; their memory belongs to the game state. */
void contrails_pools_forget(void);

/* Empties the pools and marks them as usable for a new map. */
void contrails_pools_make_valid(void);

/* Marks the pools as unusable when a map ends. */
void contrails_pools_make_invalid(void);

/* Removes every point, and every contrail that no object holds any more. The others go on without points. */
void __fastcall contrails_delete_all(void);

/* Finds the leaf and cluster of every point again after another part of the level has been loaded. Points
   outside of any cluster are left as they are. */
void contrails_update_locations(void);

/* Creates a contrail for an attachment of an object and adds its first points if it is switched on. */
long __fastcall contrail_create_for_attachment(long object_index, short marker_index, long tag_index);

/* During a tick, an emitting contrail requests at least one point per marker, skipping markers that
   coincide with their newest point. Detaching stops emission and leaves the existing points to age. */
void __fastcall contrail_update(long contrail_index, bool detach, real dt);

/* Emission and aging use the full frame time. A change in emission adds a zero-scale point, which tapers
   the ribbon if its width scales. Detached contrails disappear when their last point expires. */
void __fastcall contrails_advance_frame(real dt);

void __fastcall contrail_delete_points(long contrail_index);

extern s_record_pool *g_contrail_points;
extern s_record_pool *g_contrails;

#endif
