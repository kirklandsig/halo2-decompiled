#ifndef PHYSLIB_CONTACT_RESPONSE_H
#define PHYSLIB_CONTACT_RESPONSE_H

/* How the physics responds when two bodies touch: a constraint keeps them apart, the contact is only reported,
   or it is ignored. Each body has one of these in response_type. The two types select a contact manager,
   the object that handles the contacts of the pair. Ignoring contacts takes precedence over reporting
   them without a constraint. Reporting alone takes precedence over keeping the bodies apart. */
enum
{
	_contact_response_constraint = 1,
	_contact_response_report_only = 2,
	_contact_response_ignore = 3
};

/* Report-only managers ignore rejection. */
enum e_contact_event_status
{
	_contact_event_accepted = 0,
	_contact_event_rejected = 1
};

#endif
