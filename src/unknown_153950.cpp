// @flags /O2 /Ob1 /arch:SSE /Gr
#include "projection_storage.h"
/* UNKNOWN_153950.CPP: the game speed (time dilation and camera shake) slots */

#include "unknown_11c920.h"
#include "globals.h"
#include <math.h>
#include <string.h>
#include "sound_sources.h"
#include "vector_angles.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "axis_rotation.h"

/* the result of the speed effects: the type, the amount and the shake */
struct s_speed_result
{
	long type;
	real amount;
	s_speed_shake shake;
};

byte g_510c60;
short g_468cec[7] = { 0, 1, 2, 3, 4, 5, 6 };

/* The seven mode pointers start with the name at 0x4539d0. */
extern __declspec(align(4)) char const g_4539d0[] = "following";

struct s_camera_mode_names
{
	char synchronized_camera[16];
	char camera[8];
	char player_view[16];
	char editor[8];
	char flying[8];
	char orbiting[12];
};

extern s_camera_mode_names const g_45398c =
{
	"xsync_camera",
	"camera",
	"first person",
	"editor",
	"flying",
	"orbiting",
};

char const *g_468cfc[7] =
{
	g_4539d0,
	g_45398c.orbiting,
	g_45398c.flying,
	g_45398c.editor,
	g_45398c.player_view,
	g_45398c.camera,
	g_45398c.synchronized_camera,
};

real function_17ca10(real x, short curve);
real function_30bf0(vector3f *v);
vector3f *random_unit_vector(dword *seed, vector3f *result);

static __forceinline bool local_player_present(long index)
{
	bool result = false;

	if (index != NONE)
		result = g_4e8c20->entries[index] != NONE;
	return result;
}

// @retail 0x153950
void function_153950(void)
{
	s_game_speed *speed = g_510c5c;
	long index;

	if (speed->duration != NONE && g_510c54->game_time - speed->start_time > speed->duration && !speed->reverse)
	{
		speed->duration = NONE;
	}
	if (speed->flags & 1)
	{
		if (speed->timer24 > 0)
		{
			speed->timer24--;
		}
		else if (speed->flags & 2)
		{
			speed->flags &= ~1;
			g_502120->value228 = 0.0f;
			g_502120->value220 = 0.0f;
			g_502120->value224 = 0.0f;
		}
	}

	for (index = 0; index < 4; index++)
	{
		if (local_player_present(index))
		{
			s_speed_slot *slot = speed->slots + index;
			real quarter_second = (real)g_510c54->field_2_3 * 0.25f;
			long rounded;
			long decay;
			long i;

			__asm
			{
				fld quarter_second
				fistp rounded
			}
			decay = 255 / rounded;

			i = 0;
			do
			{
				if (slot->decay[i] > 0)
				{
					slot->decay[i] = (byte)(slot->decay[i] - decay < 0 ? 0 : slot->decay[i] - decay);
				}
				i++;
			}
			while (i < 4);
			if (slot->decay89 > 0)
			{
				slot->decay89 -= decay;
			}
			slot->flag0 = 0;
			if (slot->timer7e > 0)
			{
				slot->timer7e--;
			}
			slot->flag1 = 0;
			if (slot->timer80 > 0)
			{
				slot->timer80--;
			}
			slot->flag2 = 0;
			if (slot->timer82 > 0)
			{
				slot->timer82--;
			}
			if (slot->timer7c > 0)
			{
				slot->timer7c--;
				if (slot->timer7c == 0)
				{
					g_502120->entries[index].value80 = 0.0f;
					g_502120->entries[index].value84 = 0.0f;
					memset(slot->values6c, 0, sizeof(slot->values6c));
				}
			}
		}
		else
		{
			long i;

			memset(&speed->slots[index], 0, sizeof(s_speed_slot));
			memset(&g_502120->entries[index], 0, sizeof(s_speed_table_entry));
			for (i = 0; i < 8; i++)
			{
				g_502120->entries[index].items[i].a = NONE;
				g_502120->entries[index].items[i].b = NONE;
				g_502120->entries[index].items[i].scale = 1.0f;
			}
		}
	}
}

void function_1542a0(short seconds, real x, real y, real z);

// @retail 0x1538b0
void function_1538b0(void)
{
	s_game_speed *speed = g_510c5c;

	memset(speed, 0, sizeof(*speed));
	speed->duration = NONE;
	speed->time2c = g_510c54->game_time;
	g_510c60 = false;
	g_4e8c28 = *g_468718;
	if (g_4e6948->state == 1)
	{
		if (g_4e0350->flags & 0x80)
		{
			function_1542a0(0, 1.0f, 1.0f, 1.0f);
		}
		else
		{
			function_1542a0(0, 0.0f, 0.0f, 0.0f);
		}
		g_510c60 = true;
	}
}

// @retail 0x153b80
void function_153b80(long index)
{
	if (index != NONE)
	{
		s_speed_slot *slot = (g_510c5c)->slots + index;

		memset(&slot->request, 0, sizeof(s_speed_request));
		slot->timer7e = 0;
		slot->flag0 = 0;
	}
}

void function_154d70(s_speed_request *request, s_speed_slot *slot, real scale);
void function_155240(s_speed_values *values, s_speed_slot *slot, real priority);

// @retail 0x153bd0
void function_153bd0(long index, real scale)
{
	if (index != NONE)
	{
		s_speed_slot *slot = &g_510c5c->slots[index];
		s_speed_request request;
		s_speed_values values;

		memset(&request, 0, sizeof(request));
		memset(&values, 0, sizeof(values));

		values.value[2] = scale * 0.01;
		values.value[0] = 1.0f;
		values.value[5] = 1.0f;
		request.type = 1;
		request.priority = 2;
		request.duration = 1.0f;
		request.amount = scale;
		request.shake = *(s_speed_shake const *)g_4686cc;
		s_speed_table_entry *entry = &g_502120->entries[index];
		entry->value80 = scale;
		entry->value84 = scale;
		function_154d70(&request, slot, scale);
		function_155240(&values, slot, scale);
	}
}

// @retail 0x153cd0
void function_153cd0(long player_index)
{
	long index = *(short *)(g_4e8c24->data + (player_index & 0xffff) * 0x21c + 0x28);

	if (index != NONE)
	{
		s_speed_table_entry *entry = g_502120->entries + index;

		entry->value80 = 0.0f;
		entry->value84 = 0.0f;
	}
}

// @retail 0x154220
void function_154220(real x, short seconds, real y, real z)
{
	s_game_time_globals *time = g_510c54;
	s_game_speed *speed;
	real scaled;
	long ticks;

	g_4e8c28.x = x;
	g_4e8c28.y = y;
	g_4e8c28.z = z;
	scaled = (real)seconds * (1.0f / 30.0f);
	scaled = scaled * (real)time->field_2_3;
	__asm
	{
		fld scaled
		fistp ticks
	}
	speed = g_510c5c;
	speed->duration = (short)ticks;
	speed->reverse = false;
	speed->start_time = time->game_time;
	g_510c60 = false;
}

// @retail 0x1542a0
void function_1542a0(short seconds, real x, real y, real z)
{
	s_game_time_globals *time = g_510c54;
	s_game_speed *speed;
	real scaled;
	long ticks;

	g_4e8c28.x = x;
	g_4e8c28.y = y;
	g_4e8c28.z = z;
	scaled = (real)seconds * (1.0f / 30.0f);
	scaled = scaled * (real)time->field_2_3;
	__asm
	{
		fld scaled
		fistp ticks
	}
	speed = g_510c5c;
	speed->duration = (short)ticks;
	speed->reverse = true;
	speed->start_time = time->game_time;
}

// @retail 0x154310
void function_154310(long index, s_speed_result *result)
{
	s_game_speed *speed = g_510c5c;

	result->amount = 0.0f;
	if (speed->duration != NONE)
	{
		real t;

		result->type = 1;
		if (g_510c60)
		{
			if (g_4e0350->flags & 0x80)
			{
				*(point3f *)&result->shake.vector = *g_468710;
			}
			else
			{
				*(point3f *)&result->shake.vector = *g_468718;
			}
		}
		else
		{
			*(point3f *)&result->shake.vector = g_4e8c28;
		}
		result->shake.scale = 1.0f;
		if (speed->duration > 0)
		{
			t = (real)(g_510c54->game_time - speed->start_time) / (real)speed->duration;
			if (0.0f > t)
				t = 0.0f;
			else if (t > 1.0f)
				t = 1.0f;
			t = function_17ca10(t, 5);
		}
		else
		{
			t = 1.0f;
		}
		result->amount = t;
		if (!speed->reverse)
		{
			result->amount = 1.0f - t;
		}
		result->amount = (0.0f > result->amount) ? 0.0f : ((result->amount > 1.0f) ? 1.0f : result->amount);
	}
	else if (index != NONE)
	{
		s_speed_slot *slot = speed->slots + index;

		if (slot->timer7e > 0 || (slot->flags & 1))
		{
			result->type = g_468cec[slot->request.type];
			result->shake = slot->request.shake;
			if (slot->request.duration > 0.0f)
			{
				result->amount = function_17ca10((real)slot->timer7e / slot->request.duration, slot->request.curve) * slot->request.amount;
			}
			else
			{
				result->amount = slot->request.amount;
			}
			result->amount = (0.0f > result->amount) ? 0.0f : ((result->amount > 1.0f) ? 1.0f : result->amount);
		}
	}
}

// @retail 0x1544e0
void function_1544e0(transform4x3f *matrix, real distance, real angle)
{
	s_random_globals *random = g_4e7408;

	if (angle != 0.0f)
	{
		vector3f axis;

		random_unit_vector(&random->seed, &axis);

		real s = (real)sin(angle);
		real c = (real)cos(angle);
		real ii = axis.i * axis.i;
		real jj = axis.j * axis.j;
		real kk = axis.k * axis.k;
		vector3f sine_axis;
		sine_axis.i = axis.i * s;
		sine_axis.j = axis.j * s;
		sine_axis.k = axis.k * s;
		matrix->scale = 1.0f;
		matrix->forward.i = (1.0f - ii) * c + ii;
		real t = 1.0f - c;
		real tij = (t * axis.i) * axis.j;
		matrix->left.i = tij - sine_axis.k;
		matrix->forward.j = tij + sine_axis.k;
		matrix->left.j = (1.0f - jj) * c + jj;
		real tk = t * axis.k;
		real tki = tk * axis.i;
		matrix->up.i = tki + sine_axis.j;
		matrix->forward.k = tki - sine_axis.j;
		matrix->up.k = (1.0f - kk) * c + kk;
		real tkj = tk * axis.j;
		matrix->up.j = tkj - sine_axis.i;
		matrix->left.k = tkj + sine_axis.i;
		matrix->position.z = 0.0f;
		matrix->position.y = 0.0f;
		matrix->position.x = 0.0f;
	}
	if (distance != 0.0f)
	{
		vector3f v;

		random_unit_vector(&random->seed, &v);
		matrix->position.x = v.i * distance;
		matrix->position.y = v.j * distance;
		matrix->position.z = v.k * distance;
	}
}

union vector2f;
real function_11cc90(vector2f const *a, vector2f const *b); /* src/unknown_11cc90.cpp */

// @retail 0x154d70
void function_154d70(s_speed_request *request, s_speed_slot *slot, real scale)
{
	s_game_time_globals *time = g_510c54;

	if (slot->request.priority > request->priority && (real)slot->timer7e * time->rate > request->duration)
	{
		return;
	}
	if (g_468cec[request->type] == 0)
	{
		return;
	}
	slot->request = *request;
	slot->request.duration = (real)time->field_2_3 * slot->request.duration;
	slot->timer7e = (short)slot->request.duration;
	slot->request.amount = slot->request.amount * scale;
	slot->flags |= 1;
}

// @retail 0x154df0
void function_154df0(long index, s_speed_bounds *bounds, s_speed_slot *slot, vector3f *direction, real priority)
{
	real timer = (real)slot->timer80;

	if (bounds->duration > timer || priority > slot->priority9c || (priority >= slot->priority9c && bounds->duration > g_510c54->rate * timer))
	{
		vector3f w;
		vector3f v;

		v = *direction;
		v.k = 0.0f;
		function_30bf0(&v);

		s_unknown_185ab0_entry *view = g_4ed284->entries + index;
		s_view_angles angles = view->angles;

		direction_from_angles(&w, angles.yaw, angles.pitch);
		w.k = 0.0f;
		function_30bf0(&w);

		if (fabs(length_sq3f(&v) - 1.0f) < 0.0001f && fabs(length_sq3f(&w) - 1.0f) < 0.0001f)
		{
			real angle = function_11cc90((vector2f const *)&w, (vector2f const *)&v);

			slot->bounds = *bounds;
			slot->priority9c = priority;
			real duration = (real)g_510c54->field_2_3 * slot->bounds.duration;
			slot->bounds.duration = duration;
			slot->timer80 = (short)duration;
			slot->forward.i = (real)cos(angle);
			slot->forward.j = (real)sin(angle);
			slot->forward.k = 0.0f;

			real scale = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, slot->bounds.lower, slot->bounds.upper);
			real rotation = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, 0.0f, 6.2831855f);
			cross3f_staged(&slot->forward, g_4687b0, &slot->vector);
			function_30bf0(&slot->vector);

			rotate_vector_170d70(&slot->vector, &slot->forward, (real)sin(rotation), (real)cos(rotation));
			vector3f_scale(&slot->vector, scale, &slot->vector);
			slot->flags |= 2;
		}
	}
}

// @retail 0x155240
void function_155240(s_speed_values *values, s_speed_slot *slot, real priority)
{
	s_game_time_globals *time = g_510c54;
	real scaled;
	long ticks;

	if (values->value[0] > time->rate * (real)slot->timer82 || priority > slot->priority98 || (priority >= slot->priority98 && values->value[0] > time->rate * (real)slot->timer82))
	{
		slot->values50 = *values;
		slot->priority98 = priority;
		scaled = (real)time->field_2_3 * slot->values50.value[0];
		__asm
		{
			fld scaled
			fistp ticks
		}
		slot->timer82 = (short)ticks;
		slot->flags |= 4;
	}
}

struct s_object;
s_object *function_badc0(long index, dword mask);
point3f *function_b9dd0(long index, point3f *point);
void function_caf60(long index, point3f *point);
__declspec(noinline) s_player_state *function_16f3a0(long index);
bool function_14ddc0(long local_player_index);
long function_14de70(long local_player_index);
long function_189fe0(s_sound_request const *request, long tag_index);
void rumble_player_play_effect(long player_index, long definition_index, long effect_index, real scale);
void function_225df0(long tag_index, long entry_index);

struct s_camera_effect_153d10
{
    short type;
    short unknown02;
    s_speed_request request;
    byte unknown24[0x4c - 0x24];
};
struct s_camera_effect_tag_153d10
{
    byte unknown00[0x14];
    dword flags;
    byte unknown18[0x6c - 0x18];
    long count;
    s_camera_effect_153d10 *effects;
    s_speed_bounds bounds;
    s_speed_values values;
    byte unknowna8[4];
    long sound_index;
};

struct s_player_axes_153d10
{
	byte unknown00[0x20];
	vector3f forward;
	vector3f up;
};

/* the cross and dot block: MSVC orders the operands of each product and sum by
   its own expression keys, so the k row's parenthesized products, its forward.j
   read through the forward pointer and the forward dot accumulated in two
   statements give retail's operand orders (any other spelling flips one of them) */
// @retail 0x153d10
void __stdcall function_153d10(long user_index, long tag_index, void *owner, void *direction, long unused, real scale, real priority, bool directional)
{
    long local_index = user_index;
    if (local_index == NONE)
        return;
    s_camera_effect_tag_153d10 *definition = (s_camera_effect_tag_153d10 *)g_4e3b44[tag_index & 0xffff].bytes;
    s_speed_slot *slot = &g_510c5c->slots[local_index];
    if (function_14ddc0(local_index))
    {
        long player_index = function_14de70(local_index);
        long unit_index = *(long *)(g_4e8c24->data + (player_index & 0xffff) * 0x21c + 0x2c);
        if (unit_index != NONE)
        {
            byte *unit = *(byte **)(g_4e0300->data + (unit_index & 0xffff) * 12 + 8);
            bool active = *(real *)(unit + 0xf0) > 0.0f;
            for (long i = 0; i < definition->count; i++)
            {
                s_camera_effect_153d10 *effect = &definition->effects[i];
                if ((active && effect->type != 1) || (!active && effect->type != 0))
                {
                    if (effect->request.duration > 0.05f && effect->request.amount > 0.05f)
                    {
                        s_speed_request request = effect->request;
                        if (active)
                        {
                            request.shake.scale = 1.0f;
                            request.shake.vector.i = 0.0f;
                            request.shake.vector.j = 0.6f;
                            request.shake.vector.k = 0.8f;
                        }
                        else
                        {
                            request.shake.scale = 1.0f;
                            request.shake.vector.i = 1.0f;
                            request.shake.vector.j = 0.0f;
                            request.shake.vector.k = 0.0f;
                        }
                        if (request.duration > 0.5f && *(short *)(unit + 0x1fc) == NONE)
                        {
                            request.duration = 0.8f;
                            request.amount = 0.6f;
                            request.priority = 1;
                            request.type = 1;
                            request.curve = 1;
                        }
                        else
                        {
                            request.duration = active ? 0.2f : 0.3f;
                            request.amount = 0.3f;
                            request.priority = 1;
                            request.type = 1;
                            request.curve = 0;
                        }
                        function_154d70(&request, slot, function_17ca10(scale, 2));
                    }
                    rumble_player_play_effect(local_index, tag_index, i, priority);
                    function_225df0(tag_index, i);
                    break;
                }
            }
        }
    }
    function_154df0(local_index, &definition->bounds, slot, (vector3f *)direction, priority);
    function_155240(&definition->values, slot, priority);
    if (definition->sound_index != NONE)
    {
        s_sound_request request;
        request.location.unknown02 = 0;
        request.location.flags = 0;
        ((byte *)&request.location)[3] = 0;
        request.location.scale = 1.0f;
        request.location.unknown08 = 0;
        request.object_index = NONE;
        request.platform_playback = NONE;
        request.marker = NULL;
        request.source = NULL;
        request.variant = NULL;
        function_189fe0(&request, definition->sound_index);
    }
    if (directional && ((long *)owner)[1] != NONE)
    {
        if (definition->flags & 0x100)
        {
            slot->decay[2] = 0xff;
            return;
        }
        long unit_index;
        if (function_14ddc0(local_index))
        {
            long player = function_14de70(local_index);
            unit_index = *(long *)(g_4e8c24->data + (player & 0xffff) * 0x21c + 0x2c);
        }
        else
        {
            unit_index = NONE;
        }
        if (function_badc0(unit_index, 3) && function_badc0(((long *)owner)[1], (dword)NONE))
        {
            s_player_state *state = function_16f3a0(local_index);
            if (state)
            {
                point3f origin, target;
                function_caf60(unit_index, &origin);
                function_b9dd0(((long *)owner)[1], &target);
                s_player_axes_153d10 *axes = (s_player_axes_153d10 *)state;
                vector3f const *forward = &axes->forward;
                vector3f const *up = &axes->up;
                vector3f delta = { target.x - origin.x, target.y - origin.y, target.z - origin.z };
                vector3f cross;
                vector3f relative;
                cross.i = axes->forward.j * axes->up.k - axes->forward.k * axes->up.j;
                cross.j = axes->forward.k * axes->up.i - axes->up.k * axes->forward.i;
                cross.k = (axes->forward.i * axes->up.j) - (forward->j * axes->up.i);
                relative.i = cross.k * delta.k + cross.j * delta.j + cross.i * delta.i;
                relative.j = forward->k * delta.k + forward->j * delta.j;
                relative.j += forward->i * delta.i;
                relative.k = up->k * delta.k + up->j * delta.j + up->i * delta.i;
                *(real *)((byte *)slot + 0x8c) = relative.i;
                *(real *)((byte *)slot + 0x90) = relative.k;
                *(real *)((byte *)slot + 0x94) = relative.j;
                slot->decay89 = 0xff;
                if (function_30bf0(&relative) != 0.0f)
                {
                    if (fabs(relative.k) > 0.5f)
                    {
                        if (relative.k > 0.0f) slot->decay[0] = 0xff;
                        else slot->decay[2] = 0xff;
                    }
                    real angle = (real)atan2(relative.j, relative.i);
                    real absolute = (real)fabs(angle);
                    if (angle < 0.785398185f || angle > 2.356194496f)
                    {
                        if (absolute > 1.570796371f) slot->decay[1] = 0xff;
                        else slot->decay[3] = 0xff;
                    }
                }
            }
        }
    }
}

extern transform4x3f *g_4687d0;
void function_141ce0(real a, real b, real c, transform4x3f *out);
int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
real function_17c900(short curve, real input);

/* a random real in [0, 1] from the seed; the cast keeps its 1/65535 scale
   apart from the caller's constants, as retail has it */
static inline real random_real_1546f0(dword *seed)
{
	return (real)(_random(seed, 0, 0) * (1.f / 65535.f));
}

static inline void point_set_1546f0(point3f *point, real x, real y, real z)
{
	point->z = z;
	point->y = y;
	point->x = x;
}

/* the rotation by the angle about the unit axis, with no translation */
static __forceinline void rotation_from_axis_1546f0(transform4x3f *matrix, vector3f const *axis, real angle)
{
    real s = (real)sin(angle);
    real c = (real)cos(angle);
    vector3f squares;
    squares.i = axis->i * axis->i;
    squares.j = axis->j * axis->j;
    squares.k = axis->k * axis->k;
    vector3f sine_axis;
    sine_axis.i = axis->i * s;
    sine_axis.j = axis->j * s;
    sine_axis.k = axis->k * s;
    matrix->scale = 1.0f;
    matrix->forward.i = (1.0f - squares.i) * c + squares.i;
    matrix->left.i = (1.0f - c) * axis->j * axis->i - sine_axis.k;
    matrix->forward.j = (1.0f - c) * axis->j * axis->i + sine_axis.k;
    matrix->left.j = (1.0f - squares.j) * c + squares.j;
    matrix->up.i = (1.0f - c) * axis->k * axis->i + sine_axis.j;
    matrix->forward.k = (1.0f - c) * axis->k * axis->i - sine_axis.j;
    matrix->up.k = (1.0f - squares.k) * c + squares.k;
    matrix->up.j = (1.0f - c) * axis->k * axis->j - sine_axis.i;
    matrix->left.k = (1.0f - c) * axis->k * axis->j + sine_axis.i;
    matrix->position.z = 0.0f;
    matrix->position.y = 0.0f;
    matrix->position.x = 0.0f;
}

/* a flag field read as word bits: retail reads these flags with a load, a
   shift and a test of the low bit */
struct s_flag_word_bits
{
	word bit0 : 1;
	word bit1 : 1;
	word bit2 : 1;
	word bit3 : 1;
	word bit4 : 1;
	word bit5 : 1;
	word bit6 : 1;
	word bit7 : 1;
	word bit8 : 1;
	word bit9 : 1;
	word bit10 : 1;
	word bit11 : 1;
	word bit12 : 1;
	word bit13 : 1;
	word bit14 : 1;
	word bit15 : 1;
};

// @retail 0x1546f0
void __stdcall function_1546f0(long local_index, transform4x3f *matrix)
{
    if (local_index == NONE)
        return;
    s_game_speed *speed = g_510c5c;
    dword flags = speed->flags;
    if (flags & 1)
    {
        real amount = *(real *)&speed->value20;
        transform4x3f transform = *g_4687d0;
        if (speed->timer24 > 0)
        {
            if (flags & 2)
                amount *= (real)speed->timer24 / (real)speed->timer26;
            else
                amount *= 1.0f - (real)speed->timer24 / (real)speed->timer26;
        }
        if (0.0f > amount)
            amount = 0.0f;
        else if (amount > 1.0f)
            amount = 1.0f;
        s_random_globals *random = g_4e7408;
        g_502120->value228 = amount;
#if GAME_BUILD
        /* retail steps the seed three times before it reads any of the three
           results, so the three angles share the last draw, and so do the
           three offsets; a compiler that reads each result as it is drawn
           gives every axis a draw of its own */
        _random(&random->seed, 0, 0);
        _random(&random->seed, 0, 0);
        real shake = random_real_1546f0(&random->seed) * 2.0f - 1.0f;
        function_141ce0(shake * speed->angles[0] * amount, shake * speed->angles[1] * amount,
            shake * speed->angles[2] * amount, &transform);
        point3f pos_offset;
        _random(&random->seed, 0, 0);
        _random(&random->seed, 0, 0);
        shake = random_real_1546f0(&random->seed) * 2.0f - 1.0f;
        point_set_1546f0(&pos_offset, shake * speed->point.y * amount, shake * speed->point.x * amount,
            shake * speed->point.z * amount);
#else
        function_141ce0((random_real_1546f0(&random->seed) * 2.0f - 1.0f) * speed->angles[0] * amount,
            (random_real_1546f0(&random->seed) * 2.0f - 1.0f) * speed->angles[1] * amount,
            (random_real_1546f0(&random->seed) * 2.0f - 1.0f) * speed->angles[2] * amount, &transform);
        point3f pos_offset;
        point_set_1546f0(&pos_offset, (random_real_1546f0(&random->seed) * 2.0f - 1.0f) * speed->point.y * amount,
            (random_real_1546f0(&random->seed) * 2.0f - 1.0f) * speed->point.x * amount,
            (random_real_1546f0(&random->seed) * 2.0f - 1.0f) * speed->point.z * amount);
#endif
        real_point3d_set(&transform.position, pos_offset.x, pos_offset.y, pos_offset.z);
        function_142a60(matrix, &transform, matrix);
    }
    else
    {
        s_speed_slot *slot = &speed->slots[local_index];
        if (slot->timer80 > 0 || (slot->flags & 2))
        {
            s_speed_bounds *bounds = &slot->bounds;
            real amount;
            if (slot->flags & 2)
                amount = 1.0f;
            else
            {
                real duration = bounds->duration;
                real age = duration - (real)slot->timer80;
                real priority = slot->priority9c;
                word curve_type = *(word *)&bounds->unknown04[0];
                real curve_val = function_17ca10(1.0f - age / duration, (short)curve_type);
                amount = curve_val * priority;
            }
            transform4x3f transform;
            vector3f axis;
            cross3f(g_4687b0, &slot->forward, &axis);
            rotation_from_axis_1546f0(&transform, &axis, amount * bounds->unknown04[1]);
            real distance = bounds->unknown04[2] * amount;
            vector3f offset;
            offset.i = slot->forward.i * distance;
            offset.j = slot->forward.j * distance;
            offset.k = slot->forward.k * distance;
            transform.position.x = slot->vector.i * amount + offset.i;
            transform.position.y = slot->vector.j * amount + offset.j;
            transform.position.z = slot->vector.k * amount + offset.k;
            function_142a60(matrix, &transform, matrix);
        }
        if (slot->timer82 > 0 || (slot->flags & 4))
        {
            transform4x3f transform = *g_4687d0;
            s_game_time_globals *time = g_510c54;
            real amount;
            if (slot->flags & 4)
                amount = 1.0f;
            else
            {
                real duration = slot->values50.value[0];
                real age = duration - (real)slot->timer82 * time->rate;
                real priority = slot->priority98;
                word curve_type = *(word *)&slot->values50.value[1];
                real curve_val = function_17ca10(1.0f - age / duration, (short)curve_type);
                amount = curve_val * priority;
            }
            real elapsed = (slot->values50.value[0] - (real)slot->timer82 * time->rate) / slot->values50.value[5];
            real curve = function_17c900(*(short *)&slot->values50.value[4], elapsed);
            real scale = (slot->values50.value[6] * curve + (1.0f - slot->values50.value[6])) * amount;
            real raw_distance = slot->values50.value[2] * scale;
            real distance = raw_distance > 0.0f ? raw_distance : 0.0f;
            real raw_angle = slot->values50.value[3] * scale;
            real angle = raw_angle > 0.0f ? raw_angle : 0.0f;
            if (slot->timer7c > 0)
            {
                real fade = (real)slot->timer7c * time->rate * 2.0f;
                distance += slot->values6c[2] * fade;
                angle += slot->values6c[3] * fade;
                real value80 = slot->values6c[0];
                real value84 = slot->values6c[1];
                s_speed_table_entry *entry = &g_502120->entries[local_index];
                entry->value80 = value80;
                entry->value84 = value84;
            }
            function_1544e0(&transform, distance, angle);
            function_142a60(matrix, &transform, matrix);
        }
    }
}
