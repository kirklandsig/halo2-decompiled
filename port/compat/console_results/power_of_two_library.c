/* port/compat/console_results/power_of_two_library.c: the two library functions that a power of two could ask, each
   counting its calls, for power_of_two.cpp. They lie in a file of their own, so that the compiler sees only their names
   where the game's file calls them. */

double exp(double x);
double log(double x);

int port_powers, port_powers_of_two, port_exp2s;

double pow(double x, double y)
{
	port_powers++;
	port_powers_of_two += x == 2.0;
	return exp(y * log(x));
}

double exp2(double x)
{
	port_exp2s++;
	return exp(x * log(2.0));
}
