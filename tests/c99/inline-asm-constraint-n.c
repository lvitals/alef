static unsigned char
constant_byte(void)
{
	unsigned char value;

	/* `N` accepts an unsigned 8-bit immediate. A harmless mov keeps the
	 * test executable in unprivileged environments. */
	__asm__ volatile ("movb %1,%0" : "=a" (value) : "N" (7));
	return value;
}

int
main(void)
{
	return constant_byte() != 7;
}
