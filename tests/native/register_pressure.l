/* Expressions deeper than the physical scratch files must spill instead of
 * failing compilation. The integer tree is right-heavy; the floating tree is
 * balanced so its Sethi-Ullman pressure exceeds the regular XMM pool. */
extern void exit(int);

void main(void)
{
	int i;
	double d;

	i = 1;
	i = (i + (i + (i + (i + (i + (i + (i + (i + (i + (i + (i + (i + (i + (i + (i + i)))))))))))))));
	d = 1.0;
	d = (((((((d + d) + (d + d)) + ((d + d) + (d + d))) + (((d + d) + (d + d)) + ((d + d) + (d + d)))) + ((((d + d) + (d + d)) + ((d + d) + (d + d))) + (((d + d) + (d + d)) + ((d + d) + (d + d))))) + (((((d + d) + (d + d)) + ((d + d) + (d + d))) + (((d + d) + (d + d)) + ((d + d) + (d + d)))) + ((((d + d) + (d + d)) + ((d + d) + (d + d))) + (((d + d) + (d + d)) + ((d + d) + (d + d)))))) + ((((((d + d) + (d + d)) + ((d + d) + (d + d))) + (((d + d) + (d + d)) + ((d + d) + (d + d)))) + ((((d + d) + (d + d)) + ((d + d) + (d + d))) + (((d + d) + (d + d)) + ((d + d) + (d + d))))) + (((((d + d) + (d + d)) + ((d + d) + (d + d))) + (((d + d) + (d + d)) + ((d + d) + (d + d)))) + ((((d + d) + (d + d)) + ((d + d) + (d + d))) + (((d + d) + (d + d)) + ((d + d) + (d + d)))))));
	exit(i + (int)d);
}
