// @flags /O2 /Ob0 /Gr
// The session manager checks for a pending departure before starting another leave request.

#include "session_states.h"

// A host can hand over the session and stay in it. States 7 and 8 count as leaving
// only if the machine also plans to leave after the handoff.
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
