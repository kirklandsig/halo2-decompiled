// @flags /O2 /GL-
// Havok releases the child agent at offset 0xc before destroying the transform agent that owns it.

class c_havok_releasable_child
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void slot5() = 0;
};

class c_havok_single_child_owner
{
public:
	virtual void slot0(int flags) = 0;

	long field_4;
	long field_8;
	c_havok_releasable_child *object;

	void havok_transform_agent_cleanup();
};

// @retail 0x2ecc60
void c_havok_single_child_owner::havok_transform_agent_cleanup()
{
	object->slot5();
	slot0(1);
}
