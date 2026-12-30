/* Keep isa/tables/x86_64.tab in sync with alef-cc/backend/amd64/six.h opcodes.
 * Host tool (system cc). Replaces isa/check_six_coverage.sh.
 *
 * Usage: check_six_coverage [repo-root]
 * Default root is cwd.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MaxOps = 256, MaxName = 64, MaxMnemonics = 512, MaxLine = 4096 };

static char opcodes[MaxOps][MaxName];
static int nopcodes;
static char tabmne[MaxMnemonics][MaxName];
static int ntabmne;

static int
have_mnemonic(const char *name)
{
	int i;

	for(i = 0; i < ntabmne; i++)
		if(!strcmp(tabmne[i], name))
			return 1;
	return 0;
}

static void
add_tab_mnemonic(const char *name)
{
	int i;
	size_t n;

	n = strlen(name);
	if(n == 0 || n >= MaxName || ntabmne >= MaxMnemonics)
		return;
	for(i = 0; i < ntabmne; i++)
		if(!strcmp(tabmne[i], name))
			return;
	memcpy(tabmne[ntabmne], name, n + 1);
	ntabmne++;
}

/* Map six.h opcode → expected .tab mnemonic, MULTI:…, INTERNAL:…, or "". */
static const char *
map_mnemonic(const char *op)
{
	static const struct { const char *op; const char *want; } map[] = {
		{ "AMOV", "mov" },
		{ "ALEA", "lea" },
		{ "AMOVSXD", "movsxd" },
		{ "AMOVZXB", "movzx" },
		{ "AMOVZXW", "movzx" },
		{ "AMOVSXB", "movsx" },
		{ "AMOVSXW", "movsx" },
		{ "AADD", "add" },
		{ "ASUB", "sub" },
		{ "AIMUL", "imul" },
		{ "AAND", "and" },
		{ "AOR", "or" },
		{ "AXOR", "xor" },
		{ "ACWD", "cqo" },
		{ "AIDIV", "idiv" },
		{ "ADIV", "div" },
		{ "ASHL", "shl" },
		{ "ASHR", "shr" },
		{ "ASAR", "sar" },
		{ "ASUBI", "sub" },
		{ "APUSH", "push" },
		{ "APOP", "pop" },
		{ "ARET", "ret" },
		{ "ASYSCALL", "syscall" },
		{ "ACMP", "cmp" },
		{ "AJMP", "jmp" },
		{ "AJMPR", "jmp" },
		{ "ACALL", "call" },
		{ "ACALLR", "call" },
		{ "ALEAPC", "lea" },
		{ "AJEQ", "je" },
		{ "AJNE", "jne" },
		{ "AJP", "jp" },
		{ "AJLT", "jl" },
		{ "AJLE", "jle" },
		{ "AJGT", "jg" },
		{ "AJGE", "jge" },
		{ "AJLO", "jb" },
		{ "AJLOS", "jbe" },
		{ "AJHI", "ja" },
		{ "AJHIS", "jae" },
		{ "AMOVSD", "movsd" },
		{ "AADDSD", "addsd" },
		{ "ASUBSD", "subsd" },
		{ "AXORPD", "xorpd" },
		{ "AMULSD", "mulsd" },
		{ "ADIVSD", "divsd" },
		{ "AUCOMISD", "ucomisd" },
		{ "ACVTSI2SD", "cvtsi2sd" },
		{ "ACVTTSD2SI", "cvttsd2si" },
		{ "AFLD", "fldt" },
		{ "AFSTP", "fstpt" },
		{ "AFILD", "fildll" },
		{ "AFISTTP", "fisttpll" },
		{ "AFOP", "MULTI:fabs fsqrt fprem" },
		{ "ACVTSS2SD", "cvtss2sd" },
		{ "ACVTSD2SS", "cvtsd2ss" },
		{ "ACVTSI2SS", "cvtsi2ss" },
		{ "ACVTTSS2SI", "cvttss2si" },
		{ "ARAW", "INTERNAL:verified byte-carrier pseudo-op; its payload is produced by the table-driven assembler" },
		{ "ALABEL", "INTERNAL:verified zero-length label pseudo-op used by six_encode's two-pass resolver" },
	};
	size_t i;

	for(i = 0; i < sizeof map / sizeof map[0]; i++)
		if(!strcmp(map[i].op, op))
			return map[i].want;
	return "";
}

static int
load_opcodes(const char *sixh)
{
	FILE *f;
	char line[MaxLine];
	int in_enum = 0;
	char *p;

	f = fopen(sixh, "r");
	if(!f){
		fprintf(stderr, "check_six_coverage: cannot open %s\n", sixh);
		return 0;
	}
	while(fgets(line, sizeof line, f)){
		if(!in_enum){
			if(strstr(line, "Opcodes.") && strstr(line, "Width is a separate field"))
				in_enum = 1;
			continue;
		}
		if(line[0] == '}' && (line[1] == ';' || line[1] == 0 || isspace((unsigned char)line[1])))
			break;
		p = line;
		while(*p == '\t' || *p == ' ')
			p++;
		if(*p != 'A')
			continue;
		/* Opcode token: A[A-Za-z0-9]+ */
		{
			char name[MaxName];
			size_t n = 0;

			while(isalnum((unsigned char)*p) && n + 1 < sizeof name)
				name[n++] = *p++;
			name[n] = 0;
			if(n > 1 && nopcodes < MaxOps){
				strcpy(opcodes[nopcodes], name);
				nopcodes++;
			}
		}
	}
	fclose(f);
	return nopcodes > 0;
}

/* `.EACH op,n  add,000  sub,010`: a `.INSTR {op}` below it stands for
 * every value of op */
static void
add_each_mnemonics(const char *each, const char *var)
{
	char buf[MaxLine], *tok, *save = NULL, *p;
	int i, at = -1, group = 0;

	strcpy(buf, each);
	for(tok = strtok_r(buf, " \t\r\n", &save); tok; tok = strtok_r(NULL, " \t\r\n", &save), group++){
		for(i = 0, p = tok; p; i++){
			tok = p;
			p = strchr(p, ',');
			if(p)
				*p++ = 0;
			if(group == 0 && !strcmp(tok, var))
				at = i;
			else if(group > 0 && i == at)
				add_tab_mnemonic(tok);
		}
	}
}

static int
load_tab_mnemonics(const char *tab)
{
	FILE *f;
	char line[MaxLine], each[MaxLine] = "";
	char *p, *q;

	f = fopen(tab, "r");
	if(!f){
		fprintf(stderr, "check_six_coverage: cannot open %s\n", tab);
		return 0;
	}
	while(fgets(line, sizeof line, f)){
		if(strncmp(line, ".EACH", 5) == 0)
			strcpy(each, line + 5);
		if(strncmp(line, ".INSTR", 6) != 0)
			continue;
		p = line + 6;
		while(*p == ' ' || *p == '\t')
			p++;
		q = p;
		while(*q && *q != ' ' && *q != '\t' && *q != '\n' && *q != '\r')
			q++;
		*q = 0;
		if(*p == '{' && q[-1] == '}'){
			q[-1] = 0;
			add_each_mnemonics(each, p + 1);
		}else
			add_tab_mnemonic(p);
	}
	fclose(f);
	return 1;
}

static int
check_multi(const char *op, const char *want, const char *tabpath)
{
	char buf[256];
	char *p, *q;
	int ok = 1;

	strncpy(buf, want + 6, sizeof buf - 1); /* after MULTI: */
	buf[sizeof buf - 1] = 0;
	for(p = buf; *p; ){
		while(*p == ' ' || *p == '\t')
			p++;
		if(!*p)
			break;
		q = p;
		while(*q && *q != ' ' && *q != '\t')
			q++;
		if(*q)
			*q++ = 0;
		if(!have_mnemonic(p)){
			printf("MISSING:  %s -> expected mnemonic '%s', not found in %s\n",
				op, p, tabpath);
			ok = 0;
		}
		p = q;
	}
	return ok;
}

int
main(int argc, char **argv)
{
	char sixh[4096], tab[4096];
	const char *root;
	const char *want;
	int i, status = 0, ncovered = 0, ninternal = 0, nmissing = 0;

	root = (argc >= 2) ? argv[1] : ".";
	if(strlen(root) + strlen("/alef-cc/backend/amd64/six.h") + 1 > sizeof sixh
	|| strlen(root) + strlen("/isa/tables/x86_64.tab") + 1 > sizeof tab){
		fprintf(stderr, "check_six_coverage: root path too long\n");
		return 2;
	}
	strcpy(sixh, root);
	strcat(sixh, "/alef-cc/backend/amd64/six.h");
	strcpy(tab, root);
	strcat(tab, "/isa/tables/x86_64.tab");

	if(!load_opcodes(sixh)){
		fprintf(stderr, "check_six_coverage: found zero opcodes in %s\n", sixh);
		return 2;
	}
	if(!load_tab_mnemonics(tab))
		return 2;

	for(i = 0; i < nopcodes; i++){
		want = map_mnemonic(opcodes[i]);
		if(!want[0]){
			printf("MISSING MAP: %s has no entry in map_mnemonic() - real drift, six.h gained an opcode nobody taught this tool about\n",
				opcodes[i]);
			status = 1;
			nmissing++;
		}else if(!strncmp(want, "INTERNAL:", 9)){
			printf("verified: %s - %s\n", opcodes[i], want + 9);
			ninternal++;
		}else if(!strncmp(want, "MULTI:", 6)){
			if(check_multi(opcodes[i], want, tab)){
				printf("covered:  %s -> %s\n", opcodes[i], want + 6);
				ncovered++;
			}else{
				status = 1;
				nmissing++;
			}
		}else if(have_mnemonic(want)){
			printf("covered:  %s -> %s\n", opcodes[i], want);
			ncovered++;
		}else{
			printf("MISSING:  %s -> expected mnemonic '%s', not found in %s\n",
				opcodes[i], want, tab);
			status = 1;
			nmissing++;
		}
	}

	printf("\n%d/%d Six opcodes verified (%d table-backed, %d internal), %d missing\n",
		ncovered + ninternal, nopcodes, ncovered, ninternal, nmissing);
	return status;
}
