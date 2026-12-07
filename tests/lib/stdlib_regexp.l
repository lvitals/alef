/*
 * <regexp.h> (Plan 9 libregexp, ported from its Alef sources): compile,
 * match with subexpressions, substitute, rune variants, and a compile
 * error reported through regerror().
 */
#include <alef.h>
#include <regexp.h>

byte	lasterr[128];

void
regerror(byte *msg)
{
	snprint(lasterr, sizeof lasterr, "%s", msg);
}

void
show(byte *re, byte *s)
{
	Reprog *p;
	Resub m[4];
	int i;

	p = regcomp(re);
	if(p == nil){
		print("%s: compile error: %s\n", re, lasterr);
		return;
	}
	for(i = 0; i < 4; i++)
		m[i].sp = m[i].ep = nil;
	if(regexec(p, s, m, 4) == 0){
		print("%s ~ %s: no\n", re, s);
		return;
	}
	print("%s ~ %s:", re, s);
	for(i = 0; i < 4 && m[i].sp != nil; i++)
		print(" [%.*s]", (int)(m[i].ep - m[i].sp), m[i].sp);
	print("\n");
}

void
main(void)
{
	Reprog *p;
	Resub m[3];
	byte out[64];
	Rune rs[16];
	int i;

	show("a+b", "xxaaabyy");
	show("^([a-z]+)@([a-z.]+)$", "ken@plan.bell");
	show("^([a-z]+)@([a-z.]+)$", "ken@plan9.bell");	/* 9 is not in [a-z.] */
	show("(foo|bar)baz", "xxbarbaz");
	show("[0-9]+\\.[0-9]*", "pi=3.14159");
	show("^abc", "xabc");
	show("a(b", "ab");

	p = regcomp("([a-z]+)=([0-9]+)");
	m[0].sp = m[0].ep = nil;
	regexec(p, "key=42", m, 3);
	regsub("\\2:\\1 (&)", out, m, 3);
	print("regsub [%s]\n", out);

	/* rune versions: match "çã" in a Rune string */
	rs[0] = 'x'; rs[1] = 0xe7; rs[2] = 0xe3; rs[3] = 'y'; rs[4] = 0;
	p = regcomp("çã");
	m[0].rsp = m[0].rep = nil;
	i = rregexec(p, rs, m, 1);	/* before reading m: argument order is unspecified */
	print("rregexec %d at %d len %d\n", i, (int)(m[0].rsp - rs), (int)(m[0].rep - m[0].rsp));
}
