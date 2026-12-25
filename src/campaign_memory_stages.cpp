// @flags /O2 /Ob1 /arch:SSE /Gr

#include "campaign_memory_stages.h"

// Campaign stages 2 and 3 support online sign-in and use a 384 KiB UI pool.
// @retail 0x18eea0
bool game_stage_is_connected_campaign(long stage)
{
	if (stage > 1 && stage <= 3)
	{
		return true;
	}
	return false;
}
