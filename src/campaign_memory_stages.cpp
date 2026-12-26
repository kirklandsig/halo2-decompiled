// @flags /O2 /Ob1 /arch:SSE /Gr

#include "campaign_memory_stages.h"
#include "game_memory_stage_callbacks.h"

// Recognizes the two campaign stages selected while connected for local or synchronous play, solo and cooperative.
// Distributed campaigns use the shared stage.
// @retail 0x18eea0
bool game_stage_is_connected_campaign(long stage)
{
	if (stage > _game_memory_stage_shared && stage <= _game_memory_stage_online_cooperative_campaign)
	{
		return true;
	}
	return false;
}
