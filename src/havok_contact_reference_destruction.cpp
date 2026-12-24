// @flags /O2 /GL-
// Havok (third-party physics library): the reference-counted object base's
// destructor.
#include "contact_manager_30c3b0.h"

// Provides the allocation size and reference count shared by contact managers and other physics objects.
// @retail 0x318970
c_havok_reference_base::~c_havok_reference_base()
{
}

// The holder destroys its embedded reference before its outer reference.
c_havok_null_contact_factory::~c_havok_null_contact_factory()
{
}
