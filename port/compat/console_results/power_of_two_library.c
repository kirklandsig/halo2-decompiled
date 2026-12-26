/* Count calls to pow and exp2 for power_of_two.cpp. Compile these definitions separately so the compiler
   cannot see their bodies when it compiles the game's gain calculation. */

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
