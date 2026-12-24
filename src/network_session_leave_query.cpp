// @flags /O2 /Ob0 /Gr
#include "session_states.h"

// Tells whether this machine is already on its way out of the session.
// @retail 0x58d90
inline bool network_session_has_begun_leaving(c_network_game_session *s)
{
	bool result = false;
	switch (s->state)
	{
	case 2:
		result = true;
		break;
	case 3:
		break;
	case 4:
		result = true;
		break;
	case 5:
		break;
	case 6:
		result = true;
		break;
	case 7:
		result = s->is_leaving_after_handoff;
		break;
	case 8:
		result = s->is_leaving_after_handoff;
		break;
	}
	return result;
}
