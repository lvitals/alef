/* Bare z80: prints through the console port, then exits 7.  No runtime. */
extern void bare_putc(int);
extern void bare_exit(int);
void
main(void)
{
	byte *s;

	s = "hi bare z80\n";
	while(*s) {
		bare_putc(*s);
		s++;
	}
	bare_exit(7);
}
