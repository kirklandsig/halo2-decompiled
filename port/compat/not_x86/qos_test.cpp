/* Run the transport probe checks twice without opening sockets.
   Both runs start at base zero. The host accepts port 1002 on the
   first run and refuses it on the second. In each run qos_start()
   closes the transport and starts it again at base 30000. */
#define main all_online_checks
#include "../../online/online_native_test.cpp"
#undef main

extern "C" void refuse_low_port(void);

int main()
{
	set_base(0);
	qos();
	XNetCleanup();
	refuse_low_port();
	set_base(0);
	qos();
	printf("%d of %d checks pass\n", checks - failures, checks);
	return failures != 0;
}
