// @flags /O2 /Ob1 /arch:SSE /Gr
/* SOUND_IMPULSE_PLAYBACK.CPP: plays a looping sound slot's sound, positioned on an
   object or not. Retail keeps the standard convention with all seven
   arguments (callers push seven words, ret 0x1c), though the fourth and
   fifth are unused. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_sources.h"
#include "sound_records.h"
#include "object_markers.h"
#include "local_cameras.h"

struct s_sound_source_description
{
	char value0;
	byte flags;
	byte unknown02[2];
	point3f position;
	vector3f direction;
	byte unknown1c[8];
	long value24;
};

long sound_impulse_slot_acquire(long tag_index);
real sound_permutation_reference_duration(long definition_index, s_sound_permutation_reference const *reference);
void object_dispatch_sound_started(long object_index, long tag_index, long sound_index);
extern s_sound_source_callbacks const g_sound_source_impulse_callback_table;
void sound_marker_initialize(short value, point3f const *position, vector3f const *direction, long tag_index, long object_index, s_sound_source_description *description);
long sound_platform_playback_from_label(long label);
long sound_play_request(s_sound_request const *request, long tag_index);
long sound_play_from_object(long object_index, long tag_index, long audible, s_sound_marker const *marker, s_sound_source_callbacks const *source, real scale, long platform_playback, char const *variant);

/* plays a looping sound slot's sound: through a sound request when there is no object
   and the sound is not positioned, else on the object (or at no object) with a source
   description; stores the sound in the slot and gives its duration */
// @retail 0x189cd0
void __stdcall sound_impulse_slot_play_permutation(long tag_index, long object_index, real scale, long a, long b, long label, long duration_address)
{
	/* the fourth and fifth arguments are unused; taking their addresses keeps
	   them on the stack as retail's seven-word convention has them */
	long const *a_reference = &a;
	long const *b_reference = &b;
	real *duration = (real *)duration_address;

	if (tag_index != NONE)
	{
		long slot_index = sound_impulse_slot_acquire(tag_index);
		if (slot_index != NONE)
		{
			long sound_index;
			s_looping_sound_slot *slot = &g_object_looping_sound_globals->slots[slot_index];
			if (duration)
			{
				*duration = sound_permutation_reference_duration(tag_index, &slot->permutation);
			}
			s_sound_tag *tag = (s_sound_tag *)g_tag_instances[tag_index & 0xffff].bytes;
			s_sound_class_view *sound_class = &((s_sound_globals_view *)g_sound_globals_definition)->classes[tag->class_index];
			s_sound_class_spatialization *spatialization = NULL;
			if (sound_class->spatialization.flags & 7)
				spatialization = &sound_class->spatialization;
			bool positioned = spatialization && (spatialization->flags & 1);

			if (scale < 0.0f)
				scale = 0.0f;
			else if (scale > 1.0f)
				scale = 1.0f;

			if (object_index == NONE && !positioned)
			{
				s_sound_request request;
				request.location.distance_mode = 0;
				request.location.flags = 0x400;
				request.location.audible = 0;
				request.location.requested_audible = 0;
				request.location.scale = scale;
				request.location.gain = 0;
				request.object_index = NONE;
				request.platform_playback = sound_platform_playback_from_label(label);
				request.variant = (char const *)&slot->permutation;
				request.marker = NULL;
				request.source = &g_sound_source_impulse_callback_table;
				sound_index = sound_play_request(&request, tag_index);
			}
			else
			{
				s_sound_source_description description;
				description.flags = 0;
				if (object_index != NONE)
				{
					s_object_marker impulse_attachment;
					object_find_markers(object_index, 0x4000095, &impulse_attachment, 1, false);
					sound_marker_initialize(impulse_attachment.node_index, &impulse_attachment.node_matrix.position,
						&impulse_attachment.node_matrix.forward, tag_index, object_index, &description);
				}
				if (spatialization)
					description.flags |= 1;
				else
					description.flags &= ~1;
				sound_index = sound_play_from_object(object_index, tag_index, positioned ? 2 : 1, (s_sound_marker *)&description,
					&g_sound_source_impulse_callback_table, scale, sound_platform_playback_from_label(label), (char const *)&slot->permutation);
				if (sound_index != NONE && object_index != NONE)
				{
					object_dispatch_sound_started(object_index, tag_index, sound_index);
				}
			}
			slot->source_index = sound_index;
			if (sound_index != NONE)
				return;
		}
	}
	if (duration)
	{
		*duration = 0.0f;
	}
}
