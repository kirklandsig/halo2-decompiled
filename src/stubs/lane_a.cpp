#include "unknown_29f5b0.h"
#include "unknown_21e230.h"

/* callees of lane A's region (0x2a0000-0x2affff) that are not decompiled yet */

/* kept outside /GL objects: moving this 0 constant into a /GL source lets LTCG fold it into `push 0` and regress 0x2760a0, 0x292080, 0x2a9e00, and 0x2a9ed0
   2026-12-03 (lane 15 r186): defined in src/unknown_291ea0.cpp it still costs 5 (those four, where retail has `mov ecx, dword ptr [0x444ae0]` + `push ecx` twice and ours `push 0` twice; and 0x292130, whose g_44af3c - 4 field then lands on it) */
#if !GAME_BUILD // the whole game has this constant in src/globals.cpp
long const g_444ae0 = 0;
#endif


























/* the saved game files manager (0x216000-0x218000) */
struct s_saved_game_file_location;


struct s_bitmap_data;
struct D3DTexture;



struct s_ai_trigger_condition;






/* callees of lane A's remaining script functions (other lanes' or not yet decompiled) */













struct s_ai_scene;
struct s_ai_scene_assignment;
