#ifndef HAVOK_CONTACT_RESPONSE_H
#define HAVOK_CONTACT_RESPONSE_H

/* The material_kind of a body gives its response type, and the types of the two bodies together select what
   manages their contacts. Ignoring them takes precedence over only reporting them, and that over a constraint
   that keeps the bodies apart. */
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
