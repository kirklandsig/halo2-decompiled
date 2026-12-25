/* The contrails, the ribbons that attachments of moving objects draw behind them. */

#ifndef CONTRAIL_POINTS_H
#define CONTRAIL_POINTS_H

#include "base_definitions.h"

#include "object_queries.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_record_pool;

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
	short point_count[4];
	long point_indices[4];
};

/* An element of g_contrail_points. Bits of flags: 1 the point is new and has not moved yet, 2 it is changing
   from state_index to the next state, 4 its last state is over. state_time advances by state_rate per second.
   A state or transition ends when state_time exceeds 1 or state_rate is zero.
   next_index is the point added before this one. */
struct s_contrail_point_datum
{
	short salt;
	byte flags;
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

struct s_contrail_object_marker
{
	byte unknown00[8];
	long marker_name;
	short tint_color_index;
	byte unknown0e[2];
	long scale_function_name;
	byte unknown14[4];
};

struct s_contrail_shader
{
	byte unknown00[0x24];
	short mode;
	byte unknown26[2];
	byte combiner_flags;
	byte unknown29;
	short blend_mode;
	short angle_fade_mode;
	byte sampler_flags;
	byte unknown2f;
};

/* The contrail tag. scale_flags tells which values the contrail's scale multiplies: 1 the rate of points, 2
   the lowest velocity, 4 the range of velocities, 8 the cone, 0x10 the inherited velocity, 0x20 the frame
   rate, 0x40 the texture step and 0x80 the texture width. In scroll_scale_flags 1 is the scrolling along u and 2 along v. */
struct s_contrail_definition
{
	/* Bits 1 and 2 preserve the newest and oldest points' alpha at the ends and 0x80 skips object tinting. */
	word render_flags;
	union
	{
		word flags;
		struct
		{
			byte scale_flags;
			byte scroll_scale_flags;
		};
	};
	real point_rate;
	real velocity_lower;
	real velocity_upper;
	real cone_angle;
	real inherited_velocity;
	short mode;
	byte unknown1a[2];
	real u_step, v_width;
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

/* A state of the points: how long it lasts and how long the change to the next one takes, in seconds, each
   at random from a range. In flags 1 and 2 let the point's scale change the start and the width of the
   duration's range, 4 and 8 those of the transition's, 0x10 the width and 0x20 the color blend. */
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

/* Allocates the pools: 256 contrails and 1024 points. */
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
