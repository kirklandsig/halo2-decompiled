/* This is the game's side of check_members (../linux_names.py). It tests how a link
   with Linux names handles these objects and class members:
   - The game builds a function table by hand from __stdcall functions, as
     src/memory/virtual_memory.cpp does. In such a link a member call passes the object as the first
     argument on the stack, which those functions do not expect. So the port replaces the
     object (port/link/member_tables.cpp).
   - The port's C code implements a class under Microsoft names, as it does for
     port/library's page allocator. The game has a shorter, weak table of its own
     but calls the later slots in the port's table.
   - The game calls port_test_device::scale and reads the static member count.
     The port defines both under Microsoft names.
   The bridge is the jumps, tables and renames that join the two sides' names. It
   must leave port_test_counted's table alone because the two layouts
   give its virtual destructor different numbers of slots.
   The program prints six results followed by "same", or "DIFF" if the stack
   pointer moves across the calls it checks. */
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))
inline void *operator new(__SIZE_TYPE__, void *where) { return where; }

class port_test_allocator
{
public:
	virtual long add(long a) { return 0; }
	virtual long mul(long a, long b) { return 0; }
};
long __stdcall port_test_add(long a) { return a + 1; }
long __stdcall port_test_mul(long a, long b) { return a * b; }
struct port_test_callbacks
{
	long (__stdcall *add)(long);
	long (__stdcall *mul)(long, long);
};
extern const port_test_callbacks port_test_callbacks_table = { port_test_add, port_test_mul };
const void *port_test_hand_object = (const void *)&port_test_callbacks_table;
port_test_allocator *volatile port_test_hand = (port_test_allocator *)&port_test_hand_object;

class port_test_library
{
public:
	port_test_library(long a);
	virtual long v0() { return 0; }
	long value;
};
class port_test_view : public port_test_library
{
public:
	virtual long v0() { return 1; }
	__forceinline port_test_view(long a) : port_test_library(a) {}
};
/* the same object as this file sees it through port_test_view3, with the slots the port fills */
class port_test_view3
{
public:
	virtual long v0();
	virtual long v1(long a);
	virtual long v2(long a, long b);
};
/* A class with a virtual destructor whose table the port writes. The destructor takes one
   slot there and two in this compiler's layout, so the table must be left alone. */
class port_test_counted
{
public:
	virtual ~port_test_counted() {}
	virtual long v1() { return 2; }
};
port_test_counted port_test_counted_object;
class port_test_device
{
public:
	long scale(long b);
	static long count;
	long value;
};

extern "C" int __cdecl port_test_members_main(int argc, char **argv) __asm__("main");
extern "C" int __cdecl port_test_members_main(int argc, char **argv)
{
	unsigned long sp[6];
	long r[6];
	char buffer[sizeof(port_test_view)];
	port_test_device device;
	(void)argc;
	(void)argv;
	PORT_TEST_SP(sp[0]);
	r[0] = port_test_hand->add(5);
	r[1] = port_test_hand->mul(6, 7);
	PORT_TEST_SP(sp[1]);
	port_test_view *view = new (buffer) port_test_view(5);
	port_test_view3 *volatile three = (port_test_view3 *)view;
	PORT_TEST_SP(sp[2]);
	r[2] = three->v1(2);
	r[3] = three->v2(3, 4);
	PORT_TEST_SP(sp[3]);
	device.value = 9;
	PORT_TEST_SP(sp[4]);
	r[4] = device.scale(3);
	PORT_TEST_SP(sp[5]);
	r[5] = port_test_device::count;
	enum { first_result_at = 19, status_at = 49 };
	char line[] = "port test: members 0000 0000 0000 0000 0000 0000 same\n";
	for (int i = 0; i < 6; i++)
		for (int k = 0; k < 4; k++)
			line[first_result_at + i * 5 + 3 - k] = "0123456789abcdef"[(r[i] >> (4 * k)) & 15];
	if (sp[0] != sp[1] || sp[2] != sp[3] || sp[4] != sp[5])
		for (int i = 0; i < 4; i++)
			line[status_at + i] = "DIFF"[i];
	write(1, line, sizeof(line) - 1);
	return 0;
}
