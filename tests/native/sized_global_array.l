/* A SIZED global array with a full `{...}` initializer list, every
 * slot given explicitly (`byte tab[6] = {...};`) - lctype.c's own
 * real trigger, `const lu_byte luai_ctype_[UCHAR_MAX + 2] = {...};`
 * (257 bytes, every slot given). six_global() previously only had
 * TWO shapes for a global initializer list: a zero-size array
 * (`type name[] = {...}`, size inferred from the list itself) and a
 * plain 1/2/4/8-byte scalar - a SIZED array (size known up front from
 * the declaration, `[6]` here) fell through to the scalar-only size
 * check and fatal()'d ("variável global de N bytes ainda não
 * suportada") for any size other than 1/2/4/8.
 *
 * Fixed by reusing writeinitlist() (already used for the zero-size
 * case) with the SIZE TAKEN FROM THE DECLARATION instead of computed
 * from the list - nothing about writeinitlist() itself assumed the
 * zero-size caller specifically.
 *
 * Expected: 10+20+30+40+50+60 = 210. */
extern void exit(int);

const byte tab[6] = { 10, 20, 30, 40, 50, 60 };

void main(void)
{
	int r;

	r = tab[0] + tab[1] + tab[2] + tab[3] + tab[4] + tab[5];
	exit(r);
}
