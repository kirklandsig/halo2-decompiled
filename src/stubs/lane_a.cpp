#include "hs_game_evaluators.h"
#include "sound_mixbins.h"

/* callees of lane A's region (0x2a0000-0x2affff) that are not decompiled yet */

/* kept outside /GL objects: moving this 0 constant into a /GL source lets LTCG fold it into `push 0` and regress 0x2760a0, 0x292080, 0x2a9e00, and 0x2a9ed0
   2026-12-03: defined in src/ai_dialogue_playback.cpp it still costs 5 (those four, where retail has `mov ecx, dword ptr [0x444ae0]` + `push ecx` twice and ours `push 0` twice; and 0x292130, whose g_ai_direction_offset_scale_table - 4 field then lands on it) */
#if !GAME_BUILD // the whole game has this constant in src/globals.cpp
long const g_sound_source_default_gain = 0;
#endif


























/* the saved game files manager (0x216000-0x218000) */
struct s_saved_game_file_location;


struct s_bitmap_data;
struct D3DTexture;



struct s_ai_trigger_condition;






/* callees of lane A's remaining script functions (other lanes' or not yet decompiled) */













struct s_ai_scene;
struct s_ai_scene_assignment;
