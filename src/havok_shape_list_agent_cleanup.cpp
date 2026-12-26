// @flags /O2 /GL-
// Slot 5 cleans up each child agent. The shared empty agent ignores that call.
// Slot 0 then destroys the list agent and frees its storage.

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

// @retail 0x2eda00
void c_havok_shape_list_cleanup_view::havok_shape_list_agent_cleanup()
{
	for (int i = 0; i < count; i++)
	{
		objects[i]->slot5();
	}
	slot0(1);
}
