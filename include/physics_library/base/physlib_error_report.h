/* The current physics error handler receives reports from the library and from world construction. */

#ifndef PHYSLIB_ERROR_REPORT_H
#define PHYSLIB_ERROR_REPORT_H

/* The third slot sends an error report to the game's handler.
   The two placeholders follow the order in c_physlib_default_error_handler. */
class c_physlib_error_handler_interface
{
public:
	virtual void destructor_slot() {}
	virtual void report_level2_slot() {}
	virtual void report(char const *title, unsigned long id, char const *message, char const *file, long line) {}
};

/* physlib_set_error_handler releases the old handler and takes over the supplied reference
   without incrementing its count. Shutdown clears it. */
extern c_physlib_error_handler_interface *g_physlib_error_handler;

#endif
