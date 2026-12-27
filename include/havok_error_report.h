/* The current physics error handler receives reports from the library and from world construction. */

#ifndef HAVOK_ERROR_REPORT_H
#define HAVOK_ERROR_REPORT_H

/* The third slot sends an error report to the game's handler.
   The two placeholders follow the order in c_havok_default_error_handler. */
class c_havok_error_handler_interface
{
public:
	virtual void destructor_slot() {}
	virtual void report_level2_slot() {}
	virtual void report(char const *title, unsigned long id, char const *message, char const *file, long line) {}
};

/* havok_set_error_handler releases the old handler and takes over the supplied reference
   without incrementing its count. Shutdown clears it. */
extern c_havok_error_handler_interface *g_havok_error_handler;

#endif
