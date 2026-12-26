/* Tells the callbacks that are set which stage of a long loading begins and which one ends. */

#ifndef LOADING_PROGRESS_H
#define LOADING_PROGRESS_H

/* The previous stage ends before its text changes. The new stage starts with up to 255 characters of
   status text and uses the override callback when one is set. */
void __stdcall loading_progress_begin(const char *text);

/* The override callback takes precedence. Disabling callbacks still ends the pending stage. */
void __fastcall loading_progress_end();

#endif
