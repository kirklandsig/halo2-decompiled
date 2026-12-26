/* Xbox Live feedback about another player. */

#ifndef ONLINE_FEEDBACK_H
#define ONLINE_FEEDBACK_H

#include <xtl.h>
#include <xonline.h>

/* Sends feedback about xuid if signed in and a task can start. feedback_kind must be a menu index
   from e_feedback_kind in settings_and_options_screens.cpp. Rows 0 and 1 are praise, 2 through 9
   are complaints. The task closes itself. */
void __fastcall online_feedback_send(const XUID *xuid, DWORD controller_index, long feedback_kind);

#endif
