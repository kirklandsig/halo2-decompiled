#ifndef HAVOK_CONTACT_RESPONSE_H
#define HAVOK_CONTACT_RESPONSE_H

/* How the physics responds when two bodies touch: a constraint keeps them apart, the contact is only reported,
   or it is ignored. Each body's material_kind gives its response type. The two types select a contact manager,
   the object that handles the contacts of the pair. Ignoring contacts takes precedence over reporting
   them without a constraint. Reporting alone takes precedence over keeping the bodies apart.
   A listener can also reject an individual contact. */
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
