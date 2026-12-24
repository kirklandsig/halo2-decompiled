// @flags /O2 /GL-
// Havok (third-party physics library): the reference-counted object base's
// destructor.
#include "contact_manager_30c3b0.h"

// @retail 0x318970
reference_base_318970::~reference_base_318970()
{
}

// The holder destroys its embedded reference before its outer reference.
holder_30c760::~holder_30c760()
{
}
