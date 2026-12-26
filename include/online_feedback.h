/* Xbox Live feedback about another player and the check for new downloads. */

#ifndef ONLINE_FEEDBACK_H
#define ONLINE_FEEDBACK_H

#include <xtl.h>
#include <xonline.h>

/* Cleared when a check starts and set when the service reports new content. */
extern bool g_online_offering_has_unseen_downloads;

/* Sends feedback about xuid if signed in and a task can start. feedback_kind must be a menu index
   from e_feedback_kind in settings_and_options_screens.cpp. Rows 0 and 1 are praise, 2 through 9
   are complaints. The task closes itself. */
void __fastcall online_feedback_send(const XUID *xuid, DWORD controller_index, long feedback_kind);

/* Returns the task checking for new content, or NONE if the check could not start. */
long __fastcall online_offering_check_new_content(void);

#endif
