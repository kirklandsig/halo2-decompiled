#ifndef HAVOK_CONTACT_RESPONSE_H
#define HAVOK_CONTACT_RESPONSE_H

/* The two material kinds select a contact manager. A listener can reject an individual contact. */
enum
{
	_contact_response_constraint = 1,
	_contact_response_report_only = 2,
	_contact_response_ignore = 3
};

enum e_contact_event_status
{
	_contact_event_accepted = 0,
	_contact_event_rejected = 1
};

#endif
