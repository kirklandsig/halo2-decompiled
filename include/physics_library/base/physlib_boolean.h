/* The physics library's yes or no in one byte, the result of tests such as whether a body is simulating or two bodies
   can collide. */

#ifndef PHYSLIB_BOOLEAN_H
#define PHYSLIB_BOOLEAN_H

/* The constructor leaves the byte for the query to set. Callers test m_bool for a nonzero result. */
class c_physlib_boolean
{
public:
	c_physlib_boolean() {}

	char m_bool;
};

#endif
