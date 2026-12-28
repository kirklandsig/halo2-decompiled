/* Tells the callbacks that are set which stage of a long loading begins and which one ends.
   loading_progress.cpp keeps an ordinary and an override callback for each of the two events.
   No function in src/ sets one. */

#ifndef LOADING_PROGRESS_H
#define LOADING_PROGRESS_H

/* Starts a loading stage and passes its status text to the begin callback if enabled and set.
   The previous stage ends before its text changes. The new stage keeps up to 255 characters
   of text. The override callback takes precedence. */
void __stdcall loading_progress_begin(const char *text);

/* Ends the pending loading stage and calls its end callback if enabled and set.
   The override callback takes precedence. The stage ends even when callbacks are disabled. */
void __fastcall loading_progress_end();

#endif
