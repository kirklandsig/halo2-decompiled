#ifndef HAVOK_CONTACT_RESPONSE_H
#define HAVOK_CONTACT_RESPONSE_H

/* The two bodies select a contact manager for the pair. A listener can also reject an individual contact.
   Each body's material_kind gives its response type. Ignoring contacts takes precedence over reporting
   them without a constraint. Reporting alone takes precedence over keeping the bodies apart. */
enum
{
	_contact_response_constraint = 1,
	_contact_response_report_only = 2,
	_contact_response_ignore = 3
};

/* A listener can reject an individual contact. */
enum e_contact_event_status
{
	_contact_event_accepted = 0,
	_contact_event_rejected = 1
};

#endif
