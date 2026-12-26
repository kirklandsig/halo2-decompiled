/* Havok uses this result for tests such as whether a body is simulating or two bodies can collide. */

#ifndef HAVOK_BOOLEAN_H
#define HAVOK_BOOLEAN_H

/* The constructor leaves the byte for the query to set. Callers test m_bool for a nonzero result. */
class hkBool
{
public:
	hkBool() {}

	char m_bool;
};

#endif
