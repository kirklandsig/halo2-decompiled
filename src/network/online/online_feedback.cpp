// @flags /O2 /Ob1 /Gr
/* Sends feedback about another player. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "online_tasks.h"
#include "online_feedback.h"

// Service codes for the last three kinds of feedback in e_feedback_kind (settings_and_options_screens.cpp).
// The last two are complaints about a message. The code does not show how they differ.
enum
{
	_online_feedback_bad_clan = 12,
	_online_feedback_message_1 = 11,
	_online_feedback_message_2 = 10
};

// Sends praise or a complaint about the player identified by xuid. The feedback kind selects a service code.
// A task, a request to Xbox Live that runs in the background, delivers it and closes itself when it finishes,
// even on failure.
// @retail 0x8d3d0
void online_feedback_send(const XUID *xuid, DWORD controller_index, long feedback_kind)
{
	XONLINE_FEEDBACK_TYPE types[] =
	{
		XONLINE_FEEDBACK_POS_ATTITUDE,
		XONLINE_FEEDBACK_POS_SESSION,
		XONLINE_FEEDBACK_NEG_NICKNAME,
		XONLINE_FEEDBACK_NEG_GAMEPLAY,
		XONLINE_FEEDBACK_NEG_SCREAMING,
		XONLINE_FEEDBACK_NEG_HARASSMENT,
		XONLINE_FEEDBACK_NEG_LEWDNESS,
		(XONLINE_FEEDBACK_TYPE)_online_feedback_bad_clan,
		(XONLINE_FEEDBACK_TYPE)_online_feedback_message_1,
		(XONLINE_FEEDBACK_TYPE)_online_feedback_message_2,
	};
	long task_index = online_task_new_if_logged_on();
	s_online_operation_record *task = online_task_try_get(task_index);

	if (task)
	{
		XONLINE_FEEDBACK_PARAMS params;
		params.lpStringParam = NULL;
		if (SUCCEEDED(XOnlineFeedbackSend(controller_index, *xuid, types[feedback_kind], &params, NULL,
			(PXONLINETASK_HANDLE)&task->handle)))
		{
			task->flags = _online_task_started_flag | _online_task_closes_itself_flag;
			task->type = _online_task_type_feedback;
			task->controller_index = controller_index;
		}
		else
		{
			online_task_close(task_index);
		}
	}
}
