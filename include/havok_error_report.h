/* The current physics error handler receives reports from the library and from world construction. */

#ifndef HAVOK_ERROR_REPORT_H
#define HAVOK_ERROR_REPORT_H

class c_havok_error_handler_interface;

/* havok_set_error_handler replaces this reference. Shutdown clears it. */
extern c_havok_error_handler_interface *g_havok_error_handler;

#endif
