/* Globals whose names spell assembler registers: a/b/c on Z80 and
 * a0/s1 on RISC-V. The back-end -> assembler name boundary must map
 * definitions and every reference consistently. */
extern void exit(int);
int a;
int b[2];
int c;
int a0;
int s1;
void
main(void)
{
	a = 3; b[1] = 4; c = 5; a0 = 6; s1 = 7;
	exit(a + b[1] + c + a0 + s1);
}
