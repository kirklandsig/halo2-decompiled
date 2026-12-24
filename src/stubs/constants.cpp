// Retail loads the default gain from 0x444ae0 before pushing it twice.
// Link-time optimization would fold the loads into immediate zeros in
// ai_play_sound_and_wait, ai_dialogue_play_object_line, hs_sound_play_impulse and hs_sound_play_labeled_impulse.
#if !GAME_BUILD
extern long const g_sound_source_default_gain = 0;
#endif
