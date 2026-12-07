/* musl signal.h: void (*sigset(int, void (*)(int)))(int); */
extern void exit(int);

void (*sigset_shape(int, void (*)(int)))(int);

void main(void)
{
	exit(0);
}
