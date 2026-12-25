#ifndef HAVOK_BOOLEAN_H
#define HAVOK_BOOLEAN_H

/* The library returns this boolean through a hidden pointer. */
class hkBool
{
public:
	hkBool() {}

	char m_bool;
};

#endif
