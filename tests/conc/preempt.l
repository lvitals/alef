/*
 * Preemption: a proc that spins without ever communicating no longer
 * keeps the processor - the platform's timer gives it to the others, so
 * the counter below advances and main gets to end the program.
 */
#include <alef.h>

int	spins;

void
spinner(void)
{
	for(;;)
		spins++;
}

void
main(void)
{
	proc spinner();
	while(spins < 3)
		;
	print("preempted\n");
	exits(nil);
}
