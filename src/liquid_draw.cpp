// @flags /O2 /arch:SSE /Gr
/* Liquid effects appear as strips of sprites along an arc. Layers of animated noise
   bend each arc, and the liquid definition controls how the strips change along it. */

#include "collision_flags.h"
#include "base_definitions.h"
#include "globals.h"
#include "impacts.h"
#include "camera_storage.h"
#include "reset_storage.h"
#include "sound_sources.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "effect_new_from_impact.h"
#include <xtl.h>
#include <string.h>
#include <math.h>
#include "layout_checks.h"

#include "liquid_draw.h"
#include "tag_function.h"
#include "particle_properties.h"
#include "fullscreen_passes.h"
#include "render_device.h"
#include "render_light_setup.h"
#include "render_filters_and_visibility.h"
#include "liquids.h"
#include "collision_queries.h"
#include "material_impact_response.h"
#include "vector3d_compression.h"
#include "sound_play_requests.h"
#include "color_packing.h"

enum
{
	k_liquid_noise_level_count = 9,
	k_liquid_maximum_arc_points = 257, // 256 segments, one sprite per segment
	k_liquid_maximum_arc_copies = 8,
	k_material_effect_tag_pair_count = 3,
	k_liquid_quadratic_term_count = 3,
	k_liquid_control_point_count = 3
};

enum e_liquid_noise_offset
{
	_liquid_noise_rotation_offset = 0,
	_liquid_noise_opacity_offset = 1,
	k_liquid_noise_offset_count
};

enum e_liquid_arc_endpoint
{
	_liquid_arc_start = 0,
	_liquid_arc_end = 1,
	k_liquid_arc_endpoint_count
};

enum e_liquid_kind
{
	_liquid_kind_targeted = 1
};

enum
{
	_material_effect_detonate = 15,
	_material_effect_first_variant = 0,
	_impact_effect_mode_default = 0,
	_impact_effect_non_deterministic = 0
};

#define k_liquid_noise_base_level_count 2
#define k_liquid_shared_noise_step_seconds (1.0f / 30.0f)
#define k_liquid_arc_use_marker_up_flag 1
#define k_liquid_arc_collide_flag 4
#define k_liquid_arc_no_perspective_flag 8
#define k_real_epsilon 0.0001f
#define k_two_pi 6.2831855f
#define k_liquid_copy_seed_shift 8
#define k_opacity_byte_max 255.0f
#define k_liquid_reduced_detail_level_drop 2
#define k_liquid_base_segment_count 4
#define k_liquid_noise_blend_count 3

// Each noise level moves between successive seeds as its phase runs from zero to one.
struct s_random_draw
{
	dword seeds[k_liquid_noise_level_count];
	real phases[k_liquid_noise_level_count];
	real time_offsets[k_liquid_noise_offset_count]; // Rotation in turns, opacity in seconds.
};
CHECK_SIZE(s_random_draw, 0x50);

// Each arc starts with zero phases, nine seeds from the game's random sequence and
// two time offsets in the range 0 to 1.
// @retail 0x50690
void liquid_noise_randomize(s_random_draw *draw)
{
	memset(draw, 0, sizeof(*draw));
	dword *seed = &g_random_seeds->seed;
	for (long i = 0; i < k_liquid_noise_level_count; i++)
		draw->seeds[i] = random_next(seed);
	draw->time_offsets[_liquid_noise_rotation_offset] = random_next_real(seed, NULL, 0);
	draw->time_offsets[_liquid_noise_opacity_offset] = random_next_real(seed, NULL, 0);
}

// The part of the arc tag that advances the noise clock.
struct s_random_draw_definition
{
	byte flags;
	byte unknown01;
	short exponent;
	byte unknown04[12];
	real period;
	byte unknown14[0x90 - 0x14];
	real rates[k_liquid_noise_level_count];
};
CHECK_OFFSET(s_random_draw_definition, rates, 0x90);

s_random_draw g_liquid_shared_noise;
bool g_liquid_shared_noise_randomized;

static __forceinline void random_draw_advance(real *time_offset, real elapsed)
{
	elapsed += *time_offset;
	*time_offset = elapsed;
}

// A null draw selects the shared noise state. Each phase wraps at one cycle and advances
// its seed just once, even when the elapsed time in seconds spans several cycles.
// @retail 0x507e0
void __stdcall liquid_noise_advance(s_random_draw *draw, const s_random_draw_definition *definition, real elapsed)
{
	long level_count = definition->exponent + k_liquid_noise_base_level_count;
	if (!draw)
	{
		draw = &g_liquid_shared_noise;
		// The shared state gets new seeds only when the flag is already set.
		if (g_liquid_shared_noise_randomized)
		{
			liquid_noise_randomize(draw);
			g_liquid_shared_noise_randomized = true;
		}
	}
	if (elapsed > 0.f)
	{
		for (long i = 0; i < level_count; i++)
		{
			if (definition->rates[i] > 0.f)
			{
				draw->phases[i] += definition->rates[i] * elapsed;
				if (draw->phases[i] >= 1.f)
				{
					draw->phases[i] -= (real)floor(draw->phases[i]);
					draw->seeds[i]++;
				}
			}
		}
		if (definition->period != 0.f)
			draw->time_offsets[_liquid_noise_rotation_offset] += elapsed / definition->period;
		random_draw_advance(&draw->time_offsets[_liquid_noise_opacity_offset], elapsed);
	}
}

// The curves and active levels of the same arc tag, used when building the strip.
struct s_noise_draw_definition
{
	byte flags;
	byte unknown01;
	short exponent;
	byte unknown04[0x34 - 4];
	s_tag_data horizontal_curve;
	s_tag_data vertical_curve;
	real vertical_bias;
	s_tag_data weight_curve;
	byte unknown50[0xd0 - 0x50];
	word active_levels;
};
CHECK_OFFSET(s_noise_draw_definition, active_levels, 0xd0);

struct s_noise_basis
{
	real scale;
	real forward[3];
	real left[3];
	real up[3];
	real origin[3];
};

struct s_noise_pair
{
	real x;
	real y;
};

// One s_sprite_strip_point with the position kept as three components.
struct s_noise_point
{
	real position[3];
	real half_width;
	real half_height;
	dword color;
};
CHECK_SIZE(s_noise_point, 0x18);

// liquid_queue_draw supplies the marker axes and packs opacity into one byte.
// First-person weapons use fewer subdivisions.
struct s_liquid_draw_payload
{
	bool is_weapon_view;
	byte opacity;
	byte unknown02[2];
	long object_index;
	long definition_index;
	long liquid_index;
	point3f position;
	point3f endpoint;
	vector3f forward;
	vector3f up;
};
CHECK_SIZE(s_liquid_draw_payload, 0x40);

// The strips share the arc's bitmap tag. Each selects a bitmap within it and supplies its own curves.
struct s_liquid_strip
{
	byte unknown00[0xc];
	short bitmap_index;
	byte unknown0e[2];
	s_tag_data half_height_curve;
	s_tag_data color_curve;
	s_tag_data opacity_curve;
	s_tag_data facing_opacity_curve;
	s_tag_data half_width_curve;
};

// The copies share a cone and rotate about the marker's forward axis.
struct s_liquid_arc
{
	byte flags;
	byte unknown01;
	short exponent;
	real length;
	short copies;
	byte unknown0a[2];
	real cone_angle;
	real period;
	byte unknown14[0x20 - 0x14];
	long effect_tag_index;
	byte unknown24[4];
	long bitmap_tag_index;
	byte unknown2c[0xd4 - 0x2c];
	long strip_count;
	s_liquid_strip *strips;
	s_tag_data amplitude_curve;
	s_tag_data alpha_curve;
};

struct s_liquid_arc_definition
{
	short unknown00;
	short kind;
	byte unknown04[0x40 - 4];
	real near_distance;
	real far_distance;
	byte unknown48[0x68 - 0x48];
	long arc_count;
	s_liquid_arc *arc_list;
};

// This view of the trace result lets the sound inherit the hit location as an s_location.
struct s_liquid_collision
{
	long type;
	real t;
	point3f point;
	s_location start_location;
	s_location end_location;
	short material_type;
	byte unknown26[2];
	plane3f plane;
	byte unknown38[0x5c - 0x38];
};

CHECK_SIZE(s_liquid_strip, 0x38);
CHECK_SIZE(s_liquid_arc, 0xec);
CHECK_OFFSET(s_liquid_arc, exponent, offsetof(s_random_draw_definition, exponent));
CHECK_OFFSET(s_liquid_arc, period, offsetof(s_random_draw_definition, period));
CHECK_OFFSET(s_liquid_arc, strips, 0xd8);
CHECK_SIZE(s_liquid_collision, 0x5c);

extern short g_surface_material_none;
long __stdcall liquid_build_noise_arc(bool reduced, dword seed,
	const s_noise_draw_definition *definition, const s_random_draw *draw,
	const s_noise_basis *basis, real amplitude, s_noise_point *points);

/* The renderer draws up to eight copies of each arc and fades them with distance from the camera.
   A collision can shorten an arc and trigger the sounds and effects for the surface it hits. */
// @retail 0x508d0
void __stdcall liquid_draw(void *payload_data)
{
	s_liquid_draw_payload *payload = (s_liquid_draw_payload *)payload_data;
	if (payload->definition_index == NONE)
		return;
	s_liquid_arc_definition *definition =
		(s_liquid_arc_definition *)g_tag_instances[payload->definition_index & 0xffff].bytes;
	if (definition->arc_count <= 0)
		return;

	// Fade the effect out between the near and far camera distances.
	vector3f to_camera;
	real fade = 1.0f;
	vector3d_from_points3d(&payload->position, &g_render_view_storage.camera.position, &to_camera);
	real distance = vector3f_normalize_get_length(&to_camera);
	if (definition->far_distance > definition->near_distance)
	{
		if (0.0f > (definition->far_distance - distance) / (definition->far_distance - definition->near_distance))
			return;
		if ((definition->far_distance - distance) / (definition->far_distance - definition->near_distance) > 1.0f)
			fade = 1.0f;
		else
		{
			fade = (definition->far_distance - distance) / (definition->far_distance - definition->near_distance);
			// This also rejects an unordered result.
			if (!(fade > 0.0f))
				return;
		}
	}

	// Reset render state before building and drawing the arcs.
	g_sprite_render_state_dirty = true;
	g_render_shader_state_dirty = true;
	shader_state_reset((s_render_reset_state *)g_reset_storage.data);

	s_noise_point points[k_liquid_maximum_arc_points];
	s_liquid_collision collision;
	s_sound_position sound_position;
	long sound_tags[k_material_effect_tag_pair_count];
	long effect_tags[k_material_effect_tag_pair_count];

	for (long arc_index = 0; arc_index < definition->arc_count; arc_index++)
	{
		s_liquid_arc *arc = &definition->arc_list[arc_index];
		if (arc->strip_count > 0 && arc->copies > 0)
		{
			transform4x3f bases[k_liquid_arc_endpoint_count];
			s_random_draw *draw;
			if (payload->liquid_index != NONE)
				draw = (s_random_draw *)liquid_get_arc_noise(payload->liquid_index, arc_index);
			else
				draw = &g_liquid_shared_noise;
			long copies = arc->copies > k_liquid_maximum_arc_copies ? k_liquid_maximum_arc_copies : arc->copies;

			// Object attachments without a liquid instance advance the shared clock once per arc drawn.
			if (payload->liquid_index == NONE)
				liquid_noise_advance(NULL, (const s_random_draw_definition *)arc, k_liquid_shared_noise_step_seconds);

			// Local up follows the marker's forward axis. Forward and left carry the horizontal
			// and vertical noise even when the endpoint moves off that axis.
			bases[_liquid_arc_start].position = payload->position;
			bases[_liquid_arc_start].scale = 1.0f;
			vector3f *up = &bases[_liquid_arc_start].up;
			vector3f *left = &bases[_liquid_arc_start].left;
			vector3f *forward = &bases[_liquid_arc_start].forward;
			if (arc->flags & k_liquid_arc_use_marker_up_flag)
			{
				*up = payload->forward;
				*left = payload->up;
				cross3f_staged(up, left, &bases[_liquid_arc_start].forward);
			}
			else
			{
				*up = payload->forward;
				*left = *g_real_math_up3d;
				cross3f_staged(up, left, &bases[_liquid_arc_start].forward);
				if (vector3f_normalize_get_length(forward) < k_real_epsilon)
				{
					*forward = *g_real_math_zero_vector3d;
					*left = *g_real_math_zero_vector3d;
				}
			}
			bases[_liquid_arc_end] = bases[_liquid_arc_start];
			point_offset_along_vector(&bases[_liquid_arc_start].position, &payload->forward, arc->length,
				&bases[_liquid_arc_end].position);

			// Place each copy around the cone, clip it to the endpoint or surface hit, and draw its strips.
			for (long copy_index = 0; copy_index < copies; copy_index++)
			{
				vector3f const *marker_forward = &payload->forward;
				real fraction = 1.0f;
				if (arc->cone_angle != 0.0f)
				{
					// The angles are evenly spaced. A nonzero period rotates all copies together.
					real angle = (real)copy_index * k_two_pi / (real)copies;
					if (arc->period != 0.0f)
						angle = draw->time_offsets[_liquid_noise_rotation_offset] * k_two_pi + angle;
					double radius = tan(arc->cone_angle) * arc->length;
					// Start each copy at the cone's base center, then offset along forward and negative left in this order.
					point_offset_along_vector(&bases[_liquid_arc_start].position, marker_forward, arc->length,
						&bases[_liquid_arc_end].position);
					bases[_liquid_arc_end].position.x = forward->i * (real)(cos(angle) * radius) +
						bases[_liquid_arc_end].position.x;
					bases[_liquid_arc_end].position.y = forward->j * (real)(cos(angle) * radius) +
						bases[_liquid_arc_end].position.y;
					bases[_liquid_arc_end].position.z = forward->k * (real)(cos(angle) * radius) +
						bases[_liquid_arc_end].position.z;
					bases[_liquid_arc_end].position.x = left->i * (real)(-(sin(angle) * radius)) +
						bases[_liquid_arc_end].position.x;
					bases[_liquid_arc_end].position.y = left->j * (real)(-(sin(angle) * radius)) +
						bases[_liquid_arc_end].position.y;
					bases[_liquid_arc_end].position.z = bases[_liquid_arc_start].left.k * (real)(-(sin(angle) * radius)) +
						bases[_liquid_arc_end].position.z;
				}

				// A targeted arc ends at the supplied point even if a surface lies in the way.
				if (definition->kind == _liquid_kind_targeted)
				{
					bases[_liquid_arc_end].position = payload->endpoint;
					if (arc->length > 0.0f)
					{
						vector3f delta;
						vector3d_from_points3d(&bases[_liquid_arc_start].position, &bases[_liquid_arc_end].position, &delta);
						fraction = magnitude3d(&delta) / arc->length;
					}
				}
				else if (arc->flags & k_liquid_arc_collide_flag)
				{
					// Ignore the source object for a liquid instance. With no instance, liquid_get_object returns NONE.
					vector3f ray;
					collision.material_type = NONE;
					vector3d_from_points3d(&bases[_liquid_arc_start].position, &bases[_liquid_arc_end].position, &ray);
					if (collision_trace_line(k_collision_liquid_mask, &bases[_liquid_arc_start].position, &ray,
						liquid_get_object(payload->liquid_index), NONE, (s_collision_test_result *)&collision))
					{
						long material_effects_tag = arc->effect_tag_index;
						fraction = collision.t;
						bases[_liquid_arc_end].position = collision.point;
						// A surface can supply primary, material and secondary responses.
						if (material_effects_tag != NONE && vector3f_normalize_get_length(&ray) > k_real_epsilon)
						{
							material_effects_select_tags(material_effects_tag, false, &collision.point,
								c_surface_material_index(g_surface_material_none),
								c_surface_material_index(collision.material_type), _material_effect_detonate,
								_material_effect_first_variant, &sound_tags[0], &effect_tags[0],
								&sound_tags[1], &effect_tags[1], &sound_tags[2], &effect_tags[2]);
							for (long n = 0; n < k_material_effect_tag_pair_count; n++)
							{
								if (effect_tags[n] != NONE)
									effect_new_from_impact(&collision.point, &ray, &collision.plane.n, effect_tags[n],
										_impact_effect_mode_default, _impact_effect_non_deterministic);
								if (sound_tags[n] != NONE)
								{
									memset(&sound_position, 0, sizeof(sound_position));
									sound_position.position = collision.point;
									sound_position.compressed_forward = vector3d_compress(&ray);
									sound_position.velocity = *g_real_math_zero_vector3d;
									sound_position.location = collision.end_location;
									sound_play_at_position(&sound_position, 1.0f, sound_tags[n]);
								}
							}
						}
					}
				}
				if (0.0f > fraction)
					fraction = 0.0f;
				else if (fraction > 1.0f)
					fraction = 1.0f;

				// A distant target can extend the arc beyond its specified length. Only the curve input is clamped.
				real amplitude = tag_function_evaluate(&arc->amplitude_curve, fraction, 0.0f);
				real alpha_scale = tag_function_evaluate(&arc->alpha_curve, fraction, 0.0f);
				long count = liquid_build_noise_arc(payload->is_weapon_view, copy_index << k_liquid_copy_seed_shift,
					(const s_noise_draw_definition *)arc,
					draw, (const s_noise_basis *)bases, amplitude, points);
				if (count <= 1)
					continue;

				// Evaluate each strip's opacity, color and size curves and submit its sprites.
				real step = 1.0f / (real)(count - 1);
				for (long strip_index = 0; strip_index < arc->strip_count; strip_index++)
				{
					s_liquid_strip *strip = &arc->strips[strip_index];
					real alpha = (real)payload->opacity * alpha_scale * fade * (1.0f / k_opacity_byte_max);
					alpha = tag_function_evaluate(&strip->opacity_curve, (real)strip_index +
						draw->time_offsets[_liquid_noise_opacity_offset], 0.0f) * alpha;
					real facing = (real)fabs((double)g_render_view_storage.camera.forward.i * marker_forward->i +
						g_render_view_storage.camera.forward.j * marker_forward->j +
						g_render_view_storage.camera.forward.k * marker_forward->k);
					alpha = tag_function_evaluate(&strip->facing_opacity_curve, facing, 0.0f) * alpha;
					for (long k = 0; k < count; k++)
					{
						real along_strip = (real)k * step;
						color4f color;
						tag_function_get_color(&strip->color_curve,
							tag_function_evaluate_fraction(&strip->color_curve, along_strip, 0.0f), (color3f *)&color.red);
						color.alpha = alpha;
						points[k].color = pack_color4f(&color);
						points[k].half_width = tag_function_evaluate(&strip->half_width_curve, along_strip, 0.0f);
						points[k].half_height = tag_function_evaluate(&strip->half_height_curve, along_strip, 0.0f);
					}
					sprite_strip_draw(arc->bitmap_tag_index, (s_sprite_strip_point const *)points, count, strip->bitmap_index,
						1.0f, 0.0f, true, !(arc->flags & k_liquid_arc_no_perspective_flag), false);
				}
			}
		}
	}

	// Turn sample alpha off again if a strip changed the sprite state.
	if (!g_sprite_render_state_dirty)
		device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
	g_sprite_render_state_dirty = true;
}

#define LIQUID_MIN(a, b) ((a) > (b) ? (b) : (a))
#define LIQUID_MAX(a, b) ((a) < (b) ? (b) : (a))
#define LIQUID_PIN(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))

/* Each level halves the spacing between noise samples along the line between the two origins.
   The function returns the number of points in the displaced strip. Reduced detail drops
   up to two levels but always leaves at least five points. */
// @retail 0x516d0
long __stdcall liquid_build_noise_arc(bool reduced, dword seed,
	const s_noise_draw_definition *definition, const s_random_draw *draw,
	const s_noise_basis *basis, real amplitude, s_noise_point *points)
{
	// Choose the subdivision level and clear the accumulated displacement and weights.
	long exponent = reduced ? LIQUID_MAX(definition->exponent - k_liquid_reduced_detail_level_drop, 0) : definition->exponent;
	long count = (k_liquid_base_segment_count << exponent) + 1;
	long level_count = exponent + k_liquid_noise_base_level_count;
	real point_step = 1.0f / (real)(count - 1);
	s_noise_pair noise[k_liquid_maximum_arc_points];
	s_noise_pair sums[k_liquid_maximum_arc_points];
	real weights[k_liquid_maximum_arc_points];
	memset(sums, 0, sizeof(sums));
	memset(weights, 0, sizeof(weights));

	// Generate, smooth and weight each active noise level.
	for (long level = 0; level < level_count; level++)
	{
		if (!(definition->active_levels & (1 << level)))
			continue;
		real phase = draw->phases[level];
		long stride = (count - 1) >> level;
		dword base_seed = draw->seeds[level] + level * k_liquid_noise_blend_count;

		// Blending three consecutive seeds keeps the motion smooth when the phase wraps.
		const real coefficients[k_liquid_noise_blend_count][k_liquid_quadratic_term_count] =
		{
			{ 0.5f, -1.0f, 0.5f },
			{ -1.0f, 1.0f, 0.5f },
			{ 0.5f, 0.0f, 0.0f }
		};
		real factors[k_liquid_noise_blend_count];
		for (long k = 0; k < k_liquid_noise_blend_count; k++)
			factors[k] = coefficients[k][0] * ((phase - 0.0f) * (phase - 0.0f)) + coefficients[k][1] * phase + coefficients[k][2];

		// Sample the three blended random sequences at this level's stride.
		dword level_seed = base_seed + seed;
		dword state = level_seed;
		long i;
		for (i = 0; i < count; i += stride)
		{
			noise[i].x = random_real_between(&state, NULL, 0, -1.0f, 1.0f) * factors[0];
			noise[i].y = random_real_between(&state, NULL, 0, -1.0f, 1.0f) * factors[0];
		}
		state = level_seed + 1;
		for (i = 0; i < count; i += stride)
		{
			noise[i].x += random_real_between(&state, NULL, 0, -1.0f, 1.0f) * factors[1];
			noise[i].y += random_real_between(&state, NULL, 0, -1.0f, 1.0f) * factors[1];
		}
		state = level_seed + 2;
		for (i = 0; i < count; i += stride)
		{
			noise[i].x += random_real_between(&state, NULL, 0, -1.0f, 1.0f) * factors[2];
			noise[i].y += random_real_between(&state, NULL, 0, -1.0f, 1.0f) * factors[2];
		}

		// Fill midpoints and fit quadratic curves across the gaps between samples.
		if (stride > 1)
		{
			real stride_step = 1.0f / (real)stride;
			for (i = stride / 2; i < count; i += stride)
			{
				noise[i].x = (noise[i + stride / 2].x + noise[i - stride / 2].x) * 0.5f;
				noise[i].y = (noise[i + stride / 2].y + noise[i - stride / 2].y) * 0.5f;
			}
			if (stride > 2)
			{
				// Each sample controls the curve between the two neighboring midpoints.
				real control_x[k_liquid_control_point_count];
				real control_y[k_liquid_control_point_count];
				control_x[0] = noise[0].x;
				control_x[1] = noise[0].x;
				control_x[2] = noise[0].x;
				control_y[0] = noise[0].y;
				control_y[1] = noise[0].y;
				control_y[2] = noise[0].y;
				for (i = 0; i < count; i += stride)
				{
					long right_index = LIQUID_MIN(i + stride / 2, count - 1);
					control_x[0] = control_x[2];
					control_y[0] = control_y[2];
					control_x[1] = noise[i].x;
					control_y[1] = noise[i].y;
					control_x[2] = noise[right_index].x;
					control_y[2] = noise[right_index].y;
					for (long j = 0; j < stride; j++)
					{
						long index = i - stride / 2 + j;
						if (LIQUID_PIN(index, 0, count - 1) != index)
							continue;
						real remaining = 1.0f - (real)j * stride_step;
						real fraction = (real)j * stride_step;
						real start = (1.0f - (real)j * stride_step) * (1.0f - (real)j * stride_step);
						real middle = fraction * remaining * 2.0f;
						real end = fraction * fraction;
						noise[index].x = end * control_x[2] + middle * control_x[1] + start * control_x[0];
						noise[index].y = end * control_y[2] + middle * control_y[1] + start * control_y[0];
					}
				}
			}
		}

		// The weight curve controls how much the finer levels contribute at each point.
		for (i = 0; i < count; i++)
		{
			real weight_factor = tag_function_evaluate(&definition->weight_curve, (real)i * point_step, 0.0f);
			real weight = (real)pow(2.0, -(double)((1.0f - weight_factor) * (real)level));
			sums[i].x += weight * noise[i].x;
			sums[i].y += weight * noise[i].y;
			weights[i] += weight;
		}
	}

	// Normalize the accumulated noise by the total weight at each point.
	long i;
	for (i = 0; i < count; i++)
	{
		if (weights[i] > 0.0f)
		{
			real inverse_weight = 1.0f / weights[i];
			sums[i].x *= inverse_weight;
			sums[i].y *= inverse_weight;
		}
		else
		{
			sums[i].x = 0.0f;
			sums[i].y = 0.0f;
		}
	}

	// Displace points along the line between the two origins using the horizontal and vertical curves.
	vector3f delta;
	vector3d_from_points3d((point3f const *)basis[_liquid_arc_start].origin,
		(point3f const *)basis[_liquid_arc_end].origin, &delta);
	for (i = 0; i < count; i++)
	{
		real fraction = (real)i * point_step;
		s_noise_pair const *sum = &sums[i];
		real horizontal = sum->x;
		real vertical = sum->y;
		// The quadratic keeps +1 fixed and maps -1 to the negative of the bias. A bias of 1 leaves the noise alone.
		if (definition->vertical_bias != 1.0f)
		{
			vertical = ((definition->vertical_bias + 1.0f) * 0.5f + vertical * ((1.0f - definition->vertical_bias) *
				0.25f)) * vertical + (1.0f - definition->vertical_bias) * 0.25f;
		}
		vector3f_add_scaled((vector3f const *)basis[_liquid_arc_start].origin, &delta, fraction, (vector3f *)points[i].position);
		vector3f_add_scaled((vector3f const *)points[i].position, (vector3f const *)basis[_liquid_arc_start].forward,
			tag_function_evaluate(&definition->horizontal_curve, fraction, 0.0f) * horizontal * amplitude,
			(vector3f *)points[i].position);
		real vertical_scale = tag_function_evaluate(&definition->vertical_curve, fraction, 0.0f) * vertical * amplitude;
		vector3f_add_scaled((vector3f const *)points[i].position, (vector3f const *)basis[_liquid_arc_start].left, vertical_scale,
			(vector3f *)points[i].position);
		points[i].half_width = 1.0f;
		points[i].half_height = 1.0f;
		points[i].color = 0;
	}
	return count;
}
