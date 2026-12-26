/* The game's side of check_members (../linux_names.py), for a link with Linux names. Two
   kinds of objects need the link's help there:
   - one whose table of functions the game builds by hand from standard calls, as
     src/string_format_and_virtual_memory.cpp does (port/link/member_tables.cpp);
   - one of a class that the port's C code implements under Microsoft names, as
     port/library's page allocator is. The game has a table of its own for such a class, a
     weak and shorter one, and calls the later slots all the same.
   The program prints the six results, and "same" behind them, or "DIFF" where the stack
   pointer moved across a call. */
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
/* the same object as another file of the game sees it, with the slots the port fills */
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
	char line[] = "port test: members 0000 0000 0000 0000 0000 0000 same\n";
	for (int i = 0; i < 6; i++)
		for (int k = 0; k < 4; k++)
			line[19 + i * 5 + 3 - k] = "0123456789abcdef"[(r[i] >> (4 * k)) & 15];
	if (sp[0] != sp[1] || sp[2] != sp[3] || sp[4] != sp[5])
		line[49] = 'D', line[50] = 'I', line[51] = 'F', line[52] = 'F';
	write(1, line, sizeof(line) - 1);
	return 0;
}
