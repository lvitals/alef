long double sqrtl(long double), sinl(long double), cosl(long double), tanl(long double), expl(long double), logl(long double), atanl(long double), asinl(long double), acosl(long double), sinhl(long double), tanhl(long double), log10l(long double), log2l(long double), expm1l(long double), log1pl(long double), cbrtl(long double), floorl(long double), ceill(long double), fabsl(long double), truncl(long double), exp2l(long double), coshl(long double), powl(long double,long double), atan2l(long double,long double), fmodl(long double,long double), hypotl(long double,long double);
static int bad;
static void puts_(char *s){ long n = 0; while(s[n]) n++; __asm__ __volatile__("syscall" : : "a"(1L), "D"(1L), "S"(s), "d"(n) : "rcx", "r11", "memory"); }
static void checkl(char *name, long double got, long double want){
	long double d = got - want;
	if(d < 0) d = -d;
	if(want < 0) want = -want;
	if(d > 4e-19L * want + 1e-4000L){ bad++; puts_("BAD long double: "); puts_(name); puts_("\n"); }
}
int main(void){
	checkl("sqrtl", sqrtl(0x8000000000000000p-62L), 0xb504f333f9de6484p-63L);
	checkl("sinl", sinl(0x8000000000000000p-63L), 0xd76aa47848677021p-64L);
	checkl("cosl", cosl(0x8000000000000000p-63L), 0x8a51407da8345c92p-64L);
	checkl("tanl", tanl(0x8000000000000000p-64L), 0x8bda7adf9a3a5219p-64L);
	checkl("expl", expl(0x8000000000000000p-63L), 0xadf85458a2bb4a9bp-62L);
	checkl("logl", logl(0xa000000000000000p-60L), 0x935d8dddaaa8ac17p-62L);
	checkl("atanl", atanl(0x8000000000000000p-63L), 0xc90fdaa22168c235p-64L);
	checkl("asinl", asinl(0x8000000000000000p-64L), 0x860a91c16b9b2c23p-64L);
	checkl("acosl", acosl(0x8000000000000000p-64L), 0x860a91c16b9b2c23p-63L);
	checkl("sinhl", sinhl(0x8000000000000000p-63L), 0x966cfe2275cc12d4p-63L);
	checkl("tanhl", tanhl(0x8000000000000000p-64L), 0xec9a9ebab4579b27p-65L);
	checkl("log10l", log10l(0xfa20000000000000p-54L), 0xc0038e8dcdd1a2e1p-62L);
	checkl("log2l", log2l(0xa000000000000000p-60L), 0xd49a784bcd1b8afep-62L);
	checkl("expm1l", expm1l(0x83126e978d4fe000p-73L), 0x832336fdc679d0f6p-73L);
	checkl("log1pl", log1pl(0x83126e978d4fe000p-73L), 0x8301aa7c61f5f970p-73L);
	checkl("cbrtl", cbrtl(0xdc00000000000000p-59L), 0xc12d8db5d601d72ap-62L);
	checkl("floorl", floorl(-0xa000000000000000p-62L), -0xc000000000000000p-62L);
	checkl("ceill", ceill(0x8666666666666800p-62L), 0xc000000000000000p-62L);
	checkl("fabsl", fabsl(-0xd000000000000000p-62L), 0xd000000000000000p-62L);
	checkl("truncl", truncl(-0xacccccccccccd000p-62L), -0x8000000000000000p-62L);
	checkl("exp2l", exp2l(0xa800000000000000p-60L), 0xb504f333f9de6484p-53L);
	checkl("coshl", coshl(0x8000000000000000p-63L), 0xc583aa8ecfaa8262p-63L);
	checkl("powl", powl(0xa000000000000000p-62L, 0xe000000000000000p-62L), 0xc5a4714bc9e97515p-59L);
	checkl("atan2l", atan2l(0xc000000000000000p-63L, -0xa000000000000000p-62L), 0xa6799ef62f4f0059p-62L);
	checkl("fmodl", fmodl(0xab33333333333000p-60L, 0xc666666666666800p-62L), 0xb333333333331000p-63L);
	checkl("hypotl", hypotl(0xe000000000000000p-62L, 0x9000000000000000p-61L), 0xb66d95dd90975ac0p-61L);
	return bad;
}
