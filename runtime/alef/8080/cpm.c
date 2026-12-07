/*
 * libalef under CP/M: the console is BDOS functions 1 and 2, and _Exit()
 * ends the program (the code generator turns it into the CP/M return).
 */
int	__cpm_bdos(int, int);
void	_Exit(int);

void
__alef_putc(int c)
{
	__cpm_bdos(2, c & 255);
}

void
__alef_exit(int code)
{
	_Exit(code);
}

/* the console's next character (BDOS function 1, echoed): Return ends
 * a line, ^Z the input */
int
__alef_getc(void)
{
	int c;

	c = __cpm_bdos(1, 0) & 255;
	if(c == 13) {
		__cpm_bdos(2, 10);
		return '\n';
	}
	if(c == 26)
		return -1;
	return c;
}

/*
 * The timer: CP/M leaves interrupts to the machine; where the machine
 * has a periodic one it comes as RST 38H (the 8080's RST 7, the Z80's
 * interrupt mode 1). Its vector goes to the runtime's interrupt
 * handler, then interrupts are turned on.
 */
void	__alef_isr(void);
void	__alef_eint(void);

int
__alef_timerinit(void)
{
	unsigned char *v;
	unsigned a;

	v = (unsigned char*)0x38;
	a = (unsigned)__alef_isr;
	v[0] = 0xc3;		/* JP */
	v[1] = a & 255;
	v[2] = a >> 8;
	__alef_eint();
	return 1;
}
