/*
 * The heap of a machine whose program sits below its stack (the Z80
 * family under CP/M or bare, a bare RISC-V): from the end of the program
 * (__end, after .bss) up to a reserve below where the stack is now.
 */
extern char __end[];

void
__alef_heapinit(char **base, char **limit)
{
	char probe;

	*base = __end;
	*limit = &probe - (sizeof(void*) == 2 ? 1024 : 65536);
}
