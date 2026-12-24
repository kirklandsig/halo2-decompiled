/* Run the original checks, including the change from the previous
   transport's base. The host here can bind even privileged ports. */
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
