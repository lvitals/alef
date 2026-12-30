/*
 * alef-cc/backend/amd64/peep.c by itself: small Inst chains in, what must
 * go and what must stay out.  [rbp-16, rbp) holds the temporaries' words.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../alef-cc/backend/amd64/six.h"

void amd64_peep(Inst *first, long lo, long hi, unsigned long long result);

/* what peep.o takes from the rest of the compiler */
Inst *amd64_sixlast;
void fatal(char *fmt, ...);
void *mallocz(unsigned long n, int clear);
void *p9malloc(unsigned long n);
void p9free(void *p);

void
fatal(char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	exit(2);
}

void *mallocz(unsigned long n, int clear) { return clear ? calloc(1, n ? n : 1) : malloc(n ? n : 1); }
void *p9malloc(unsigned long n) { return malloc(n ? n : 1); }
void p9free(void *p) { free(p); }

static int failures, checks;
static Inst *head, *tail;

static void
check(int ok, const char *what)
{
	checks++;
	if(!ok) {
		fprintf(stderr, "FAIL: %s\n", what);
		failures++;
	}
}

static Adres
reg(int r)
{
	Adres a;

	memset(&a, 0, sizeof a);
	a.type = Dreg;
	a.reg = r;
	return a;
}

static Adres
mem(int base, long off)
{
	Adres a;

	memset(&a, 0, sizeof a);
	a.type = Dmem;
	a.reg = base;
	a.ival = off;
	return a;
}

static Adres
con(long v)
{
	Adres a;

	memset(&a, 0, sizeof a);
	a.type = Dconst;
	a.ival = v;
	return a;
}

static void
put(int op, Adres dst, Adres src)
{
	Inst *i;

	i = calloc(1, sizeof *i);
	if(i == NULL)
		exit(2);
	i->op = op;
	i->width = 8;
	i->dst = dst;
	i->src = src;
	if(tail != NULL)
		tail->next = i;
	else
		head = i;
	tail = i;
}

static void
start(void)
{
	head = tail = NULL;
	put(ALABEL, con(1), con(0));
}

/* ends the function, cleans it and counts the instructions left */
static int
finish(void)
{
	Inst *i;
	int n;

	put(ARET, con(0), con(0));
	amd64_sixlast = tail;
	amd64_peep(head, -16, 0, SIX_GPR(Rax));
	n = 0;
	for(i = head; i != NULL; i = i->next)
		n += i->op != ALABEL && i->op != ARET;
	return n;
}

static int
stores(int base)
{
	Inst *i;
	int n;

	n = 0;
	for(i = head; i != NULL; i = i->next)
		n += i->op == AMOV && i->dst.type == Dmem && i->dst.reg == base;
	return n;
}

int
main(void)
{
	/* a word stored and read back: rax = rdi + rsi, no memory */
	start();
	put(AMOV, reg(Rax), reg(Rdi));
	put(AMOV, mem(Rbp, -8), reg(Rax));
	put(AMOV, reg(Rax), mem(Rbp, -8));
	put(AADD, reg(Rax), reg(Rsi));
	check(finish() == 2, "a store, a reload and a copy go");
	check(stores(Rbp) == 0, "a word nothing reads is not stored");

	/* a result nothing reads */
	start();
	put(AMOV, reg(Rcx), con(5));
	put(AMOV, reg(Rax), con(7));
	check(finish() == 1 && head->next->dst.reg == Rax && head->next->src.ival == 7,
		"a dead move goes, the result stays");

	/* memory a pointer names is written and read as it was */
	start();
	put(AMOV, mem(Rdi, 0), reg(Rsi));
	put(AMOV, reg(Rcx), mem(Rdi, 0));
	put(AMOV, mem(Rdi, 0), reg(Rcx));
	put(AMOV, reg(Rax), mem(Rdi, 0));
	finish();
	check(stores(Rdi) == 2, "stores through a pointer stay");
	check(tail->op == ARET, "the chain still ends in the return");

	/* a frame word that is not a temporary's */
	start();
	put(AMOV, mem(Rbp, -24), reg(Rdi));
	put(AMOV, reg(Rax), con(0));
	finish();
	check(stores(Rbp) == 1, "a word outside the temporaries' stays");

	/* the register is overwritten between the store and the reload */
	start();
	put(AMOV, reg(Rax), reg(Rdi));
	put(AMOV, mem(Rbp, -8), reg(Rax));
	put(AMOV, reg(Rax), mem(Rsi, 0));
	put(AMOV, mem(Rsi, 8), reg(Rax));
	put(AMOV, reg(Rax), mem(Rbp, -8));
	finish();
	check(tail->op == ARET && stores(Rsi) == 1, "the other store stays");
	{
		Inst *i, *last = NULL;

		for(i = head; i->op != ARET; i = i->next)
			last = i;
		check(last->dst.type == Dreg && last->dst.reg == Rax &&
			!(last->src.type == Dmem && last->src.reg == Rsi),
			"the reload gives the first value, not the one in RAX since");
	}

	printf("test_peep: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
