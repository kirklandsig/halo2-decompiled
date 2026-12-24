// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include "sound_permutation_timing.h"

struct s_animation_ref;

struct s_animation_state
{
	byte unknown00[4];
	char a;
	char b;
	word c;

	void sound_set_previous_permutation(s_animation_ref *ref, byte value);
	void sound_set_pending_permutation(s_animation_ref *ref, short value);
};

struct s_packed_value;
struct s_set_ref;

long sound_get_pending_permutation(s_animation_state *state, s_animation_ref *ref);
short sound_get_previous_permutation(s_animation_state *state, s_animation_ref *ref);
dword sound_permutation_get_used_mask(s_animation_ref *ref, s_packed_value *value);
void sound_permutation_set_used_mask(s_packed_value *value, s_animation_ref *ref, dword data);
short sound_choose_unused_permutation(s_set_ref *ref, short offset, dword *used_mask, short previous,
	dword *seed, bool *all_used, bool mirror);

/* picks a permutation for a set: the pending one if there is one, else a new one
   from the unused mask, which it then stores back */
// @retail 0x219070
short sound_pitch_range_next_permutation(short set_index, s_sound_definition const *definition)
{
	s_permutation_set *set = &g_sound_globals_definition->sets[definition->pitch_range_base + (short)set_index];
	s_animation_ref *ref = (s_animation_ref *)definition;
	if ((short)sound_get_pending_permutation((s_animation_state *)set, ref) != NONE)
	{
		short permutation = (short)sound_get_pending_permutation((s_animation_state *)set, ref);
		((s_animation_state *)set)->sound_set_pending_permutation(ref, NONE);
		((s_animation_state *)set)->sound_set_previous_permutation(ref, (byte)permutation);
		return permutation;
	}
	dword permutations = sound_permutation_get_used_mask(ref, (s_packed_value *)set);
	short permutation = sound_choose_unused_permutation((s_set_ref *)definition, (short)set_index, &permutations,
		(short)sound_get_previous_permutation((s_animation_state *)set, ref), &g_random_seeds->seed, NULL, false);
	sound_permutation_set_used_mask((s_packed_value *)set, ref, permutations);
	((s_animation_state *)set)->sound_set_previous_permutation(ref, (byte)permutation);
	return permutation;
}
