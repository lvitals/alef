/*
 * libalef `check` failure handler - see users_guide.md's Error Handling
 * section: ALEFcheck is a global function pointer applications may
 * override; the default prints the location/message and aborts the
 * process. No dedicated codegen hook was needed for `check` itself:
 * type.c's own OCHECK handling already rewrites it into a plain
 * `if(!(cond)) (*ALEFcheck)(loc, msg);` before cemit.c ever sees it
 * (confirmed with `alefc -d t` - see cemit.c's file header on that
 * technique), so cstmnt()'s generic OIF case emits it like any other
 * `if`.
 */
#include <u.h>
#include <libc.h>
#include "alefrt.h"

void
ALEFcheckdflt(unsigned char *loc, unsigned char *msg)
{
	fprint(2, "%s: %s\n", loc, msg?msg:(unsigned char*)"check");
	abort();
}

void	(*ALEFcheck)(unsigned char*, unsigned char*) = ALEFcheckdflt;
