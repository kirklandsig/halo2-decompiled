// @flags /O2 /arch:SSE /Gr
/* Liquid effects appear as strips of sprites along an arc. Layers of animated noise
   bend each arc, and the liquid definition controls how the strips change along it. */

#include "base_definitions.h"
#include "globals.h"
#include "impacts.h"
#include "camera_storage.h"
#include "reset_storage.h"
#include "sound_sources.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "slot_handler.h"
#include "effect_new_from_impact.h"
#include <xtl.h>
#include <string.h>
#include <math.h>

/* Each arc keeps 80 bytes of noise state. The two time offsets drive cone rotation
   and strip opacity, respectively. */
struct s_random_draw
{
	dword words[9];
	real phases[9];
	real reals[2];
};

static inline dword random_draw_next(dword *seed)
{
	*seed = *seed * 0x19660d + 0x3c6ef35f;
	return *seed >> 16;
}

static inline real random_draw_real(dword *seed)
{
	return (real)random_draw_next(seed) * (1.f / 65535.f);
}

// Each arc starts with zero phases, nine seeds from the game's random sequence and
// two time offsets in the range 0 to 1.
// @retail 0x50690
void liquid_noise_randomize(s_random_draw *draw)
{
	memset(draw, 0, sizeof(*draw));
	dword *seed = &g_random_seeds->seed;
	for (long i = 0; i < 9; i++)
		draw->words[i] = random_draw_next(seed);
	draw->reals[0] = random_draw_real(seed);
	draw->reals[1] = random_draw_real(seed);
}

struct s_random_draw_definition
{
	short unknown00;
	short additional_word_count;
	byte unknown04[12];
	real period;
	byte unknown14[0x90 - 0x14];
	real rates[9];
};

s_random_draw g_liquid_shared_noise;
bool g_liquid_shared_noise_randomized;

static __forceinline void random_draw_advance(real *value, real elapsed)
{
	elapsed += *value;
	*value = elapsed;
}

// A null draw selects the shared noise state. Each phase wraps at one cycle and advances
// its seed just once, even when the elapsed time in seconds spans several cycles.
// @retail 0x507e0
void __stdcall liquid_noise_advance(s_random_draw *draw, const s_random_draw_definition *definition, real elapsed)
{
	long count = definition->additional_word_count + 2;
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
		for (long i = 0; i < count; i++)
		{
			if (definition->rates[i] > 0.f)
			{
				draw->phases[i] += definition->rates[i] * elapsed;
				if (draw->phases[i] >= 1.f)
				{
					draw->phases[i] -= (real)floor(draw->phases[i]);
					draw->words[i]++;
				}
			}
		}
		if (definition->period != 0.f)
			draw->reals[0] += elapsed / definition->period;
		random_draw_advance(&draw->reals[1], elapsed);
	}
}

struct s_noise_curve
{
	long size;
	const byte *data;
};

struct s_noise_draw_definition
{
	short unknown00;
	short exponent;
	byte unknown04[0x34 - 4];
	s_noise_curve horizontal_curve;
	s_noise_curve vertical_curve;
	real bias;
	s_noise_curve weight_curve;
	byte unknown50[0xd0 - 0x50];
	word active_levels;
};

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

/* The strip renderer reads width and amount as the sprite's half-width and half-height.
   The flags field holds the packed color. */
struct s_noise_point
{
	real position[3];
	real width;
	real amount;
	dword flags;
};

real tag_function_evaluate_fraction(void const *function, real input, real range);

/* liquid_queue_draw stores opacity as a byte from 0 to 255. The type flag selects
   reduced detail for a first-person weapon. */
struct s_liquid_draw_payload
{
	bool type;
	byte opacity;
	byte unknown02[2];
	long a;
	long definition_index;
	long liquid_index;
	point3f position;
	point3f endpoint;
	vector3f first;
	vector3f second;
};

/* Each 56-byte strip has its own color, size and opacity curves. The renderer uses
   the sequence field as a bitmap index. */
struct s_liquid_strip
{
	byte unknown00[0xc];
	short sequence;
	byte unknown0e[2];
	s_noise_curve amount_curve;
	s_noise_curve colour_curve;
	s_noise_curve index_curve;
	s_noise_curve facing_curve;
	s_noise_curve width_curve;
};

/* Each 236-byte arc can have several copies. Flag 1 uses the marker's up vector in place
   of world up. Flag 4 enables collision tests except for kind 1. Flag 8 turns off
   perspective correction for segment midpoints and widths. */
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
	s_noise_curve amplitude_curve;
	s_noise_curve alpha_curve;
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

/* The 92-byte result of collision_trace_line supplies the hit point, plane and surface material. */
struct s_liquid_collision
{
	long type;
	real t;
	point3f point;
	dword start_location[2];
	s_location end_location;
	short material;
	byte unknown26[2];
	plane3f plane;
	byte unknown38[0x5c - 0x38];
};

typedef char assert_liquid_strip_size[(sizeof(s_liquid_strip) == 0x38) ? 1 : -1];
typedef char assert_liquid_arc_size[(sizeof(s_liquid_arc) == 0xec) ? 1 : -1];
typedef char assert_liquid_collision_size[(sizeof(s_liquid_collision) == 0x5c) ? 1 : -1];

struct s_render_reset_state;
struct s_collision_test_result;
struct s_tag_data;
struct s_sprite_strip_point;
extern byte g_sprite_render_state_dirty;
extern byte g_render_shader_state_dirty;
extern short g_surface_material_none;
real vector3f_normalize_get_length(vector3f *v);
void shader_state_reset(s_render_reset_state *state);
byte *liquid_get_arc_noise(long index, long element_index);
long liquid_get_object(long index);
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *collision);
void material_effects_select_tags(long tag_index, bool ignore_distance, point3f const *point, c_surface_material_index element_index,
	c_surface_material_index entry_element_index, long index, long variant, long *first_value04, long *second_value04,
	long *first_value, long *second_value, long *first_value0c, long *second_value0c);
dword vector3d_compress(vector3f const *vector);
long sound_play_at_position(s_sound_position const *position, real scale, long tag_index);
real tag_function_evaluate(s_tag_data const *function, real input, real range);
dword tag_function_get_packed_color(s_tag_data const *function, real input);
void tag_function_get_color(s_tag_data const *function, real input, color3f *color);
color3f *unpack_color3f(dword pixel, color3f *color);
dword __cdecl pack_color4f(const color4f *color);
bool __stdcall sprite_strip_draw(long tag, s_sprite_strip_point const *points, long count, long bitmap,
	real cosine, real sine, bool segments, bool perspective, bool filtered);
void device_state_write_cached(D3DRENDERSTATETYPE state, dword value);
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
			if (!(fade > 0.0f))
				return;
		}
	}

	g_sprite_render_state_dirty = true;
	g_render_shader_state_dirty = true;
	shader_state_reset((s_render_reset_state *)g_reset_storage.data);

	s_noise_point points[257];
	s_liquid_collision collision;
	s_sound_position sound_position;
	long first_values[3];
	long second_values[3];

	for (long i = 0; i < definition->arc_count; i++)
	{
		s_liquid_arc *arc = &definition->arc_list[i];
		if (arc->strip_count > 0 && arc->copies > 0)
		{
			transform4x3f bases[2];
			s_random_draw *draw;
			if (payload->liquid_index != NONE)
				draw = (s_random_draw *)liquid_get_arc_noise(payload->liquid_index, i);
			else
				draw = &g_liquid_shared_noise;
			long copies = arc->copies > 8 ? 8 : arc->copies;
			// Arcs without an instance advance the shared noise by 1/30 of a second.
			if (payload->liquid_index == NONE)
				liquid_noise_advance(NULL, (const s_random_draw_definition *)arc, 1.0f / 30.0f);

			bases[0].position = payload->position;
			bases[0].scale = 1.0f;
			vector3f *up = &bases[0].up;
			vector3f *left = &bases[0].left;
			vector3f *forward = &bases[0].forward;
			if (arc->flags & 1)
			{
				*up = payload->first;
				*left = payload->second;
				cross3f_staged(up, left, &bases[0].forward);
			}
			else
			{
				*up = payload->first;
				*left = *g_real_math_up3d;
				cross3f_staged(up, left, &bases[0].forward);
				if (vector3f_normalize_get_length(forward) < 0.0001f)
				{
					*forward = *g_real_math_zero_vector3d;
					*left = *g_real_math_zero_vector3d;
				}
			}
			bases[1] = bases[0];
			point_offset_along_vector(&bases[0].position, &payload->first, arc->length, &bases[1].position);

			for (long j = 0; j < copies; j++)
			{
				vector3f const *first = &payload->first;
				real fraction = 1.0f;
				if (arc->cone_angle != 0.0f)
				{
					// The angles are evenly spaced. A nonzero period rotates all copies together.
					real angle = (real)j * 6.2831855f / (real)copies;
					if (arc->period != 0.0f)
						angle = draw->reals[0] * 6.2831855f + angle;
					double radius = tan(arc->cone_angle) * arc->length;
					// This order of operations matches the original's code.
					point_offset_along_vector(&bases[0].position, first, arc->length, &bases[1].position);
					bases[1].position.x = forward->i * (real)(cos(angle) * radius) + bases[1].position.x;
					bases[1].position.y = forward->j * (real)(cos(angle) * radius) + bases[1].position.y;
					bases[1].position.z = forward->k * (real)(cos(angle) * radius) + bases[1].position.z;
					bases[1].position.x = left->i * (real)(-(sin(angle) * radius)) + bases[1].position.x;
					bases[1].position.y = left->j * (real)(-(sin(angle) * radius)) + bases[1].position.y;
					bases[1].position.z = bases[0].left.k * (real)(-(sin(angle) * radius)) + bases[1].position.z;
				}
				// Kind 1 uses the supplied endpoint and skips the collision test.
				if (definition->kind == 1)
				{
					bases[1].position = payload->endpoint;
					if (arc->length > 0.0f)
					{
						vector3f delta;
						vector3d_from_points3d(&bases[0].position, &bases[1].position, &delta);
						fraction = magnitude3d(&delta) / arc->length;
					}
				}
				else if (arc->flags & 4)
				{
					vector3f ray;
					collision.material = NONE;
					vector3d_from_points3d(&bases[0].position, &bases[1].position, &ray);
					if (collision_trace_line(0x680000d, &bases[0].position, &ray,
						liquid_get_object(payload->liquid_index), NONE, (s_collision_test_result *)&collision))
					{
						long effect_tag = arc->effect_tag_index;
						fraction = collision.t;
						bases[1].position = collision.point;
						if (effect_tag != NONE && vector3f_normalize_get_length(&ray) > 0.0001f)
						{
							material_effects_select_tags(effect_tag, false, &collision.point, c_surface_material_index(g_surface_material_none),
								c_surface_material_index(collision.material), 15, 0, &first_values[0], &second_values[0],
								&first_values[1], &second_values[1], &first_values[2], &second_values[2]);
							for (long n = 0; n < 3; n++)
							{
								if (second_values[n] != NONE)
									effect_new_from_impact(&collision.point, &ray, &collision.plane.n, second_values[n], 0, 0);
								if (first_values[n] != NONE)
								{
									memset(&sound_position, 0, sizeof(sound_position));
									sound_position.position = collision.point;
									sound_position.compressed_forward = vector3d_compress(&ray);
									sound_position.velocity = *g_real_math_zero_vector3d;
									sound_position.location = collision.end_location;
									sound_play_at_position(&sound_position, 1.0f, first_values[n]);
								}
							}
						}
					}
				}
				if (0.0f > fraction)
					fraction = 0.0f;
				else if (fraction > 1.0f)
					fraction = 1.0f;

				// The length fraction controls the arc's amplitude and opacity.
				real amplitude = tag_function_evaluate((s_tag_data const *)&arc->amplitude_curve, fraction, 0.0f);
				real alpha_scale = tag_function_evaluate((s_tag_data const *)&arc->alpha_curve, fraction, 0.0f);
				long count = liquid_build_noise_arc(payload->type, j << 8, (const s_noise_draw_definition *)arc,
					draw, (const s_noise_basis *)bases, amplitude, points);
				if (count <= 1)
					continue;
				real step = 1.0f / (real)(count - 1);
				for (long m = 0; m < arc->strip_count; m++)
				{
					s_liquid_strip *strip = &arc->strips[m];
					real alpha = (real)payload->opacity * alpha_scale * fade * (1.0f / 255.0f);
					alpha = tag_function_evaluate((s_tag_data const *)&strip->index_curve, (real)m + draw->reals[1], 0.0f) * alpha;
					real facing = (real)fabs((double)g_render_view_storage.camera.forward.i * first->i + g_render_view_storage.camera.forward.j * first->j +
						g_render_view_storage.camera.forward.k * first->k);
					alpha = tag_function_evaluate((s_tag_data const *)&strip->facing_curve, facing, 0.0f) * alpha;
					for (long k = 0; k < count; k++)
					{
						real t = (real)k * step;
						color4f colour;
						tag_function_get_color((s_tag_data const *)&strip->colour_curve,
							tag_function_evaluate_fraction(&strip->colour_curve, t, 0.0f), (color3f *)&colour.red);
						colour.alpha = alpha;
						points[k].flags = pack_color4f(&colour);
						points[k].width = tag_function_evaluate((s_tag_data const *)&strip->width_curve, t, 0.0f);
						points[k].amount = tag_function_evaluate((s_tag_data const *)&strip->amount_curve, t, 0.0f);
					}
					sprite_strip_draw(arc->bitmap_tag_index, (s_sprite_strip_point const *)points, count, strip->sequence,
						1.0f, 0.0f, true, !(arc->flags & 8), false);
				}
			}
		}
	}

	if (!g_sprite_render_state_dirty)
		device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
	g_sprite_render_state_dirty = true;
}

#define MIN_516D0(a, b) ((a) > (b) ? (b) : (a))
#define FLOOR_516D0(a, b) ((a) < (b) ? (b) : (a))
#define PIN_516D0(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))

/* Each level halves the spacing between noise samples along the line between the two origins.
   The function returns the number of points in the displaced strip. Reduced detail drops
   up to two levels but always leaves at least five points. */
// @retail 0x516d0
long __stdcall liquid_build_noise_arc(bool reduced, dword seed,
	const s_noise_draw_definition *definition, const s_random_draw *draw,
	const s_noise_basis *basis, real amplitude, s_noise_point *points)
{
	long exponent = reduced ? FLOOR_516D0(definition->exponent - 2, 0) : definition->exponent;
	long count = (4 << exponent) + 1;
	long level_count = exponent + 2;
	real inverse_count = 1.0f / (real)(count - 1);
	s_noise_pair noise[257];
	s_noise_pair sums[257];
	real weights[257];
	memset(sums, 0, sizeof(sums));
	memset(weights, 0, sizeof(weights));
	for (long level = 0; level < level_count; level++)
	{
		if (!(definition->active_levels & (1 << level)))
			continue;
		real phase = draw->phases[level];
		long stride = (count - 1) >> level;
		dword base_seed = draw->words[level] + level * 3;
		// Blending three consecutive seeds keeps the motion smooth when the phase wraps.
		const real coeffs[3][3] = {
			{ 0.5f, -1.0f, 0.5f },
			{ -1.0f, 1.0f, 0.5f },
			{ 0.5f, 0.0f, 0.0f }
		};
		real factors[3];
		for (long k = 0; k < 3; k++)
			factors[k] = coeffs[k][0] * ((phase - 0.0f) * (phase - 0.0f)) + coeffs[k][1] * phase + coeffs[k][2];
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
		if (stride > 1)
		{
			real inverse_stride = 1.0f / (real)stride;
			for (i = stride / 2; i < count; i += stride)
			{
				noise[i].x = (noise[i + stride / 2].x + noise[i - stride / 2].x) * 0.5f;
				noise[i].y = (noise[i + stride / 2].y + noise[i - stride / 2].y) * 0.5f;
			}
			if (stride > 2)
			{
				// Each sample controls the curve between the two neighboring midpoints.
				real wx[3];
				real wy[3];
				wx[0] = noise[0].x;
				wx[1] = noise[0].x;
				wx[2] = noise[0].x;
				wy[0] = noise[0].y;
				wy[1] = noise[0].y;
				wy[2] = noise[0].y;
				for (i = 0; i < count; i += stride)
				{
					long right_index = MIN_516D0(i + stride / 2, count - 1);
					wx[0] = wx[2];
					wy[0] = wy[2];
					wx[1] = noise[i].x;
					wy[1] = noise[i].y;
					wx[2] = noise[right_index].x;
					wy[2] = noise[right_index].y;
					for (long j = 0; j < stride; j++)
					{
						long index = i - stride / 2 + j;
						if (PIN_516D0(index, 0, count - 1) != index)
							continue;
						real remaining = 1.0f - (real)j * inverse_stride;
						real fraction = (real)j * inverse_stride;
						real start = (1.0f - (real)j * inverse_stride) * (1.0f - (real)j * inverse_stride);
						real middle = fraction * remaining * 2.0f;
						real end = fraction * fraction;
						noise[index].x = end * wx[2] + middle * wx[1] + start * wx[0];
						noise[index].y = end * wy[2] + middle * wy[1] + start * wy[0];
					}
				}
			}
		}
		// The weight curve controls how much the finer levels contribute at each point.
		for (i = 0; i < count; i++)
		{
			real value = tag_function_evaluate((s_tag_data const *)&definition->weight_curve, (real)i * inverse_count, 0.0f);
			real weight = (real)pow(2.0, -(double)((1.0f - value) * (real)level));
			sums[i].x += weight * noise[i].x;
			sums[i].y += weight * noise[i].y;
			weights[i] += weight;
		}
	}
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
	vector3f delta;
	vector3d_from_points3d((point3f const *)basis[0].origin, (point3f const *)basis[1].origin, &delta);
	for (i = 0; i < count; i++)
	{
		real fraction = (real)i * inverse_count;
		s_noise_pair const *sum = &sums[i];
		real horizontal = sum->x;
		real vertical = sum->y;
		if (definition->bias != 1.0f)
		{
			vertical = ((definition->bias + 1.0f) * 0.5f + vertical * ((1.0f - definition->bias) * 0.25f)) * vertical + (1.0f - definition->bias) * 0.25f;
		}
		vector3f_add_scaled((vector3f const *)basis[0].origin, &delta, fraction, (vector3f *)points[i].position);
		vector3f_add_scaled((vector3f const *)points[i].position, (vector3f const *)basis[0].forward,
			tag_function_evaluate((s_tag_data const *)&definition->horizontal_curve, fraction, 0.0f) * horizontal * amplitude,
			(vector3f *)points[i].position);
		real vertical_scale = tag_function_evaluate((s_tag_data const *)&definition->vertical_curve, fraction, 0.0f) * vertical * amplitude;
		vector3f_add_scaled((vector3f const *)points[i].position, (vector3f const *)basis[0].left, vertical_scale,
			(vector3f *)points[i].position);
		points[i].width = 1.0f;
		points[i].amount = 1.0f;
		points[i].flags = 0;
	}
	return count;
}
