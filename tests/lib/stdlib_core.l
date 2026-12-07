/*
 * <alef.h> library: runes/UTF-8, tokenize, strtoi/strtoui, pow10,
 * Inf/NaN, Arg, errstr/werrstr, random numbers, print family.
 */
#include <alef.h>

void
main(int argc, byte **argv)
{
	byte buf[64], *f[8], s[] = "  alpha beta\tgamma  ", *e, *p;
	Rune r;
	Arg *a;
	int n, i;

	if(argc < 1 || argv[0] == nil)	/* main(argc, argv) receives them (C99 route too) */
		print("no args\n");

	/* runes */
	n = chartorune(&r, "çx");
	print("chartorune %d %x runelen %d\n", n, r, runelen(r));
	n = runetochar(buf, &r);
	buf[n] = 0;
	print("runetochar %d utflen %d fullrune %d/%d\n", n, utflen("aç€"), fullrune(buf, 1), fullrune(buf, 2));
	print("utfrune %s utfrrune %s utfutf %s\n", utfrune("xyçz", 0xe7), utfrrune("a.b.c", '.'), utfutf("hello world", "wor"));
	print("upper %x lower %x alpha %d space %d\n", toupperrune(0xe7), tolowerrune('Q'), isalpharune(0xe7), isspacerune(' '));

	/* strings */
	n = tokenize(s, f, 8);
	print("tokenize %d:", n);
	for(i = 0; i < n; i++)
		print(" [%s]", f[i]);
	print("\n");
	print("strtoi %d %d %d", strtoi("  -42x", &e, 10), strtoi("0x1f", nil, 0), strtoi("777", nil, 8));
	print(" rest=%s strtoui %u\n", e, strtoui("4000000000", nil, 10));

	/* numbers */
	print("pow10 %g %g %g\n", pow10(3), pow10(-2), pow10(12));
	print("inf %d %d nan %d %d\n", isInf(Inf(1), 1), isInf(Inf(-1), -1), isNaN(NaN()), isNaN(1.0));
	srand(1);
	n = 0;
	for(i = 0; i < 1000; i++){
		int v = nrand(10);
		if(v < 0 || v >= 10)
			n++;
	}
	print("nrand out of range %d\n", n);

	/* errors */
	werrstr("custom %d", 7);
	rerrstr(buf, sizeof buf);
	print("errstr [%s]\n", buf);

	/* arguments: prog -v -o file -xy rest */
	{
		byte *av[] = { "prog", "-v", "-o", "file", "-xy", "rest", nil };

		a = arginit(6, av);
		while(r = argopt(a)){
			switch(r){
			case 'o':
				p = argf(a);
				print("opt o=%s\n", p);
				break;
			default:
				print("opt %c\n", r);
			}
		}
		print("arg0 %s left %d first %s\n", a->arg0, a->ac, a->av[0]);
	}

	n = snprint(buf, sizeof buf, "%d-%s", 12, "ab");
	p = smprint("sm%d", 5);
	print("snprint %d %s smprint %s\n", n, buf, p);
	e = seprint(buf, buf+4, "%s", "truncated");
	print("seprint [%s] %d\n", buf, (int)(e - buf));
}
