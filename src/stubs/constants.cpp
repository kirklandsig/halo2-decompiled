// Retail loads the default gain from 0x444ae0 before pushing it twice.
// Link-time optimization would fold the loads into immediate zeros in
// 0x2760a0, 0x292080, 0x2a9e00 and 0x2a9ed0.
#if !GAME_BUILD
extern long const g_sound_source_default_gain = 0;
#endif
