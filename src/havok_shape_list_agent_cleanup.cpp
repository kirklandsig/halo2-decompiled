// @flags /O2 /GL-
// Havok (third-party physics library): telling every listed object, then
// destroying itself through the first virtual slot.

class c_havok_shape_list_releasable_child
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void slot5() = 0;
};

class c_havok_shape_list_cleanup_view
{
public:
	virtual void slot0(int flags) = 0;

	long field_4;
	long field_8;
	c_havok_shape_list_releasable_child **objects;
	int count;

	void havok_shape_list_agent_cleanup();
};

// Releases every child agent of a shape list and then destroys the agent itself.
// @retail 0x2eda00
void c_havok_shape_list_cleanup_view::havok_shape_list_agent_cleanup()
{
	for (int i = 0; i < count; i++)
	{
		objects[i]->slot5();
	}
	slot0(1);
}
