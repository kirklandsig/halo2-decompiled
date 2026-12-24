// @flags /O2 /Gr
/* These subsystems share a heap for each memory stage. When the stage changes, game_memory_switch_stage
   calls the dispose functions and frees the old heap if there was one. It creates a new heap and calls
   the initialize functions with the stage number from game_memory_select_stage (1 to 5). */

#include "base_definitions.h"

void network_memory_dispose(void);
void __stdcall network_memory_initialize(long stage);
void user_interface_memory_pool_release(void);
void __stdcall user_interface_memory_pool_create(long stage);
void saved_game_memory_dispose(void);
void __stdcall saved_game_memory_initialize(long stage);
void voice_memory_dispose(void);
void __stdcall voice_memory_initialize(long stage);
void online_result_upload_memory_dispose(void);
void __stdcall online_result_upload_memory_initialize(long stage);
void sound_wma_memory_dispose(void);
void __stdcall sound_wma_memory_initialize(long stage);
void animation_cache_memory_dispose(void);
void __stdcall animation_cache_memory_initialize(long stage);
void geometry_cache_memory_dispose(void);
void __stdcall geometry_cache_memory_initialize(long stage);

struct s_callback_pair
{
	void (*dispose)(void);
	void (__stdcall *initialize)(long stage);
};

s_callback_pair g_game_memory_stage_callback_table[8] =
{
	{ network_memory_dispose, network_memory_initialize },
	{ user_interface_memory_pool_release, user_interface_memory_pool_create },
	{ saved_game_memory_dispose, saved_game_memory_initialize },
	{ voice_memory_dispose, voice_memory_initialize },
	{ online_result_upload_memory_dispose, online_result_upload_memory_initialize },
	{ sound_wma_memory_dispose, sound_wma_memory_initialize },
	{ animation_cache_memory_dispose, animation_cache_memory_initialize },
	{ geometry_cache_memory_dispose, geometry_cache_memory_initialize },
};