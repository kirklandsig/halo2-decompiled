// @flags /O2 /GL-
// The simple and null contact managers share a base that stores their allocation size and reference count.
// The null contact factory destroys its embedded manager before its own base.

#include "havok_null_contacts.h"

// @retail 0x318970
c_havok_reference_base::~c_havok_reference_base()
{
}

c_havok_null_contact_factory::~c_havok_null_contact_factory()
{
}
