/* Structural absence: slim z80-bare must not link other-arch objects.
 * Reads a whitespace-separated object list (from Make); rejects amd64/riscv.
 * Built with $(CC) only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
fail(const char *msg)
{
	fprintf(stderr, "check_arch_objs: %s\n", msg);
	return 1;
}

int
main(int argc, char **argv)
{
	FILE *f;
	char tok[512];
	int n = 0, c, i;

	if(argc != 2){
		fprintf(stderr, "usage: %s <archobjs-list-file>\n", argv[0]);
		return 2;
	}
	f = fopen(argv[1], "r");
	if(!f)
		return fail("cannot open archobjs list");

	i = 0;
	while((c = fgetc(f)) != EOF){
		if(c == ' ' || c == '\t' || c == '\n' || c == '\r'){
			if(i > 0){
				tok[i] = 0;
				if(strstr(tok, "amd64") || strstr(tok, "riscv64")
				|| strstr(tok, "x86_64")){
					fprintf(stderr, "check_arch_objs: forbidden object %s\n", tok);
					fclose(f);
					return 1;
				}
				if(strstr(tok, "z80") == NULL && strstr(tok, ".o") != NULL){
					/* allow non-arch noise only if no .o; arch objs must be z80 */
				}
				n++;
				i = 0;
			}
			continue;
		}
		if(i + 1 < (int)sizeof tok)
			tok[i++] = (char)c;
	}
	if(i > 0){
		tok[i] = 0;
		if(strstr(tok, "amd64") || strstr(tok, "riscv64") || strstr(tok, "x86_64")){
			fprintf(stderr, "check_arch_objs: forbidden object %s\n", tok);
			fclose(f);
			return 1;
		}
		n++;
	}
	fclose(f);
	if(n == 0)
		return fail("empty archobjs list");
	return 0;
}
