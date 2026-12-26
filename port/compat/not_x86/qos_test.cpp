/* Runs the transport probe checks with a simulated host that first accepts
   and then refuses the low probe port. Both runs start at base zero.
   In each run qos_start() closes the transport and restarts it at a new base. */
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
