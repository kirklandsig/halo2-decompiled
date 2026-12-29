// @flags /O2 /GL-
// Destructors for the null contact factory and the reference base shared by the simple and null contact managers.
// The factory destroys its embedded manager before its own base.

#include "physlib_null_contacts.h"

// @retail 0x318970
c_physlib_reference_base::~c_physlib_reference_base()
{
}

c_physlib_null_contact_factory::~c_physlib_null_contact_factory()
{
}
