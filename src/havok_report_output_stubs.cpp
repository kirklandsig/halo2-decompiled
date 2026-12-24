// @flags /O2 /GL-
// These output callbacks have no effect in retail. Its dispatch retains four
// separate cases and a default call, all reaching the shared ret at callback_empty.
// Separate compilation retains those calls; identical-code folding shares
// their empty bodies with the game's existing empty callback.
void __cdecl havok_ignore_level_zero_report(char const *) {}
void __cdecl havok_ignore_level_one_report(char const *) {}
void __cdecl havok_ignore_level_two_report(char const *) {}
void __cdecl havok_ignore_level_three_report(char const *) {}
void __cdecl havok_ignore_unknown_report_level() {}
