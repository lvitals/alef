/* Bare layout check: initialized .data must land in the RAM region
 * when linked with machines/z80-romram.mem (ROM@0 + RAM@0x8000). */
extern void bare_exit(int);
int marker = 0x5a5a;
void
main(void)
{
	bare_exit(marker == 0x5a5a ? 42 : 1);
}
