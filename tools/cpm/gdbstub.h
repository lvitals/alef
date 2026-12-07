/*
 * gdb's remote protocol for the emulated CPU, no network: on the standard
 * input and output (-gdb -: the debugger started the emulator, "target
 * remote | cpm -gdb - ..."; the program's console goes to stderr), or on a
 * terminal of the debugger the emulator starts (-debugger COMMAND: a
 * pseudo-terminal, gdb's serial line, "COMMAND -ex 'target remote
 * /dev/pts/N' PROGRAM.elf"; the program keeps the console).
 *
 * The registers of every CPU of the family in one order, 16 bits each,
 * little-endian: AF BC DE HL SP PC IX IY AF' BC' DE' HL' IR (the 8080's
 * past HL and SP read as they are, unused). Breakpoints are flags of the
 * stub, checked before each instruction: no instruction is written to the
 * memory. A stop of the run - HALT where the run does not end, an opcode
 * the CPU lacks, the Z280's division by zero - is reported as a signal,
 * the program's end as its exit code.
 */
#include <errno.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/wait.h>

enum { GdbMax = 4096, GdbPoll = 4096 };

static int gdb_in = -1, gdb_out = -1;
static int gdb_owned;		/* the debugger started the emulator */
static int gdb_step;		/* stop before the next instruction */
static int gdb_running;		/* resumed, no stop reported */
static int gdb_polls;
static pid_t gdb_child;		/* -debugger: the debugger */
static const char *gdb_debugger;
static unsigned char gdb_bkpt[0x10000];
static const char gdb_hex[] = "0123456789abcdef";

static int
gdb_hexval(int c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

static void
gdb_close(void)
{
	if (gdb_out >= 0)
		close(gdb_out);
	if (gdb_in >= 0 && gdb_in != gdb_out)
		close(gdb_in);
	gdb_in = gdb_out = -1;
	gdb_on = 0;
	gdb_running = 0;
}

/* the debugger gone without a detach: the emulator it started ends too */
static void
gdb_gone(void)
{
	gdb_close();
	if (gdb_owned)
		exit(0);
}

static int
gdb_getc(void)
{
	unsigned char c;
	int n;

	do
		n = read(gdb_in, &c, 1);
	while (n < 0 && errno == EINTR);
	return n == 1 ? c : -1;
}

static int
gdb_write(const char *p, int n)
{
	int k;

	while (n > 0) {
		k = write(gdb_out, p, n);
		if (k < 0 && errno == EINTR)
			continue;
		if (k <= 0)
			return -1;
		p += k;
		n -= k;
	}
	return 0;
}

static int
gdb_put(const char *data)
{
	static char buf[GdbMax + 8];
	unsigned sum = 0;
	int n = 0, c;

	buf[n++] = '$';
	for (; *data && n < GdbMax; data++) {
		buf[n++] = *data;
		sum += (unsigned char)*data;
	}
	buf[n++] = '#';
	buf[n++] = gdb_hex[(sum >> 4) & 15];
	buf[n++] = gdb_hex[sum & 15];
	for (;;) {
		if (gdb_write(buf, n) < 0)
			return -1;
		c = gdb_getc();
		if (c == '+')
			return 0;
		if (c != '-')
			return -1;
	}
}

/* a packet's data in buf, its length; -1: the debugger gone */
static int
gdb_get(char *buf, int size)
{
	unsigned sum, got;
	int c, n, h, l;

	for (;;) {
		do
			c = gdb_getc();
		while (c >= 0 && c != '$');
		if (c < 0)
			return -1;
		n = 0;
		sum = 0;
		while ((c = gdb_getc()) >= 0 && c != '#') {
			if (n < size - 1)
				buf[n++] = c;
			sum += c;
		}
		if (c < 0 || (h = gdb_getc()) < 0 || (l = gdb_getc()) < 0)
			return -1;
		buf[n] = 0;
		got = (unsigned)(gdb_hexval(h) << 4 | gdb_hexval(l));
		if (got == (sum & 255)) {
			if (gdb_write("+", 1) < 0)
				return -1;
			return n;
		}
		if (gdb_write("-", 1) < 0)
			return -1;
	}
}

static int32 *
gdb_reg(int n)
{
	switch (n) {
	case 0: return &AF;
	case 1: return &BC;
	case 2: return &DE;
	case 3: return &HL;
	case 4: return &SP;
	case 5: return &PC;
	case 6: return &IX;
	case 7: return &IY;
	case 8: return &AF1;
	case 9: return &BC1;
	case 10: return &DE1;
	case 11: return &HL1;
	case 12: return &IR;
	}
	return NULL;
}

static char *
gdb_putword(char *p, unsigned v)
{
	*p++ = gdb_hex[(v >> 4) & 15];
	*p++ = gdb_hex[v & 15];
	*p++ = gdb_hex[(v >> 12) & 15];
	*p++ = gdb_hex[(v >> 8) & 15];
	return p;
}

static unsigned
gdb_getword(const char *p)
{
	return (unsigned)(gdb_hexval(p[0]) << 4 | gdb_hexval(p[1]) |
		gdb_hexval(p[2]) << 12 | gdb_hexval(p[3]) << 8);
}

/* report a stop (sig) and serve the debugger until it resumes */
static void
gdb_serve(int sig)
{
	static char in[GdbMax], out[GdbMax];
	unsigned long a, n, i;
	char *p, *q;
	int r, report;

	/* a stop is reported to a resume; the first one, to the "?" */
	report = gdb_running;
	gdb_running = 0;
	sprintf(out, "S%02x", sig);
	if (report && gdb_put(out) < 0) {
		gdb_gone();
		return;
	}
	for (;;) {
		if (gdb_get(in, sizeof in) < 0) {
			gdb_gone();
			return;
		}
		out[0] = 0;
		switch (in[0]) {
		case '?':
			sprintf(out, "S%02x", sig >= 0 ? sig : 5);
			break;
		case 'q':
			if (!strncmp(in, "qSupported", 10))
				sprintf(out, "PacketSize=%x;swbreak+", GdbMax - 16);
			else if (!strcmp(in, "qAttached"))
				strcpy(out, gdb_owned ? "0" : "1");
			break;
		case 'g':
			for (p = out, r = 0; r < 13; r++)
				p = gdb_putword(p, (unsigned)*gdb_reg(r) & 0xffff);
			*p = 0;
			break;
		case 'G':
			for (p = in + 1, r = 0; r < 13 && strlen(p) >= 4; r++, p += 4)
				*gdb_reg(r) = gdb_getword(p);
			strcpy(out, "OK");
			break;
		case 'p':
			r = (int)strtol(in + 1, NULL, 16);
			if (gdb_reg(r) == NULL)
				strcpy(out, "E01");
			else
				*gdb_putword(out, (unsigned)*gdb_reg(r) & 0xffff) = 0;
			break;
		case 'P':
			r = (int)strtol(in + 1, &p, 16);
			if (gdb_reg(r) == NULL || *p != '=' || strlen(p + 1) < 4)
				strcpy(out, "E01");
			else {
				*gdb_reg(r) = gdb_getword(p + 1);
				strcpy(out, "OK");
			}
			break;
		case 'm':
			a = strtoul(in + 1, &p, 16);
			n = *p == ',' ? strtoul(p + 1, NULL, 16) : 0;
			if (n > (GdbMax - 16) / 2)
				n = (GdbMax - 16) / 2;
			for (q = out, i = 0; i < n; i++) {
				unsigned b = GET_BYTE((uint32)(a + i));

				*q++ = gdb_hex[b >> 4];
				*q++ = gdb_hex[b & 15];
			}
			*q = 0;
			break;
		case 'M':
			a = strtoul(in + 1, &p, 16);
			n = *p == ',' ? strtoul(p + 1, &p, 16) : 0;
			if (*p != ':') {
				strcpy(out, "E01");
				break;
			}
			for (p++, i = 0; i < n && p[0] && p[1]; i++, p += 2)
				PUT_BYTE((uint32)(a + i), gdb_hexval(p[0]) << 4 | gdb_hexval(p[1]));
			strcpy(out, "OK");
			break;
		case 'Z':
		case 'z':
			if (in[1] != '0' && in[1] != '1') {
				out[0] = 0;	/* no watchpoints: unsupported */
				break;
			}
			a = strtoul(in + 3, NULL, 16);
			gdb_bkpt[a & 0xffff] = in[0] == 'Z';
			strcpy(out, "OK");
			break;
		case 'c':
		case 's':
			if (in[1])
				PC = (int32)strtoul(in + 1, NULL, 16);
			gdb_step = in[0] == 's';
			gdb_running = 1;
			return;
		case 'k':
			gdb_close();
			exit(0);
		case 'D':
			gdb_put("OK");
			gdb_owned = 0;
			gdb_close();
			return;
		}
		if (gdb_put(out) < 0) {
			gdb_gone();
			return;
		}
	}
}

/* before an instruction: a step done, a breakpoint, the debugger's Ctrl-C */
static void
gdb_here(void)
{
	struct pollfd pf;
	unsigned char c;
	int sig = -1;

	if (gdb_step || gdb_bkpt[PC & 0xffff])
		sig = 5;
	else if (++gdb_polls >= GdbPoll) {
		gdb_polls = 0;
		pf.fd = gdb_in;
		pf.events = POLLIN;
		while (poll(&pf, 1, 0) == 1) {
			if (!(pf.revents & POLLIN) || read(gdb_in, &c, 1) != 1) {
				gdb_gone();
				return;
			}
			if (c == 0x03)
				sig = 2;
		}
	}
	if (sig < 0)
		return;
	gdb_step = 0;
	gdb_serve(sig);
}

/* the run stopped where it cannot go on (sig): the debugger sees the
 * state; then the run ends */
static void
gdb_fault(int sig)
{
	if (gdb_on)
		gdb_serve(sig);
}

/* the program's end, its exit code */
static void
gdb_exit(int code)
{
	char buf[8];

	if (gdb_on) {
		sprintf(buf, "W%02x", code & 0xff);
		gdb_put(buf);
		gdb_close();
	}
	if (gdb_child > 0) {
		while (waitpid(gdb_child, NULL, 0) < 0 && errno == EINTR)
			;
		gdb_child = 0;
	}
}

/* -gdb -: the protocol on the standard input and output as they are now;
 * the program's console on stderr from now on, no input */
static void
gdb_stdio(void)
{
	int fd;

	fflush(stdout);
	gdb_out = dup(1);
	gdb_in = dup(0);
	dup2(2, 1);
	if ((fd = open("/dev/null", O_RDONLY)) >= 0) {
		dup2(fd, 0);
		close(fd);
	}
	gdb_owned = 1;
}

/* -debugger: the debugger on a terminal of its own; prog the program
 * (its .elf beside it, when there is one) */
static int
gdb_spawn(const char *prog)
{
	struct termios t;
	char *cmd, *elf, *p;
	const char *pts, *args;
	size_t n;
	int m;

	m = posix_openpt(O_RDWR | O_NOCTTY);
	if (m < 0 || grantpt(m) < 0 || unlockpt(m) < 0 || (pts = ptsname(m)) == NULL) {
		perror("debugger terminal");
		return -1;
	}
	if (tcgetattr(m, &t) == 0) {
		cfmakeraw(&t);
		tcsetattr(m, TCSANOW, &t);
	}
	n = strlen(prog);
	elf = malloc(n + 5);
	if (elf == NULL)
		return -1;
	strcpy(elf, prog);
	p = strrchr(elf, '.');
	if (p != NULL && strchr(p, '/') == NULL)
		strcpy(p, ".elf");
	else
		strcat(elf, ".elf");
	if (access(elf, R_OK) != 0)
		elf[0] = 0;
	/* the connection first, before the commands of the command's own
	 * options (-ex, -x run in order); the program last */
	args = gdb_debugger + strcspn(gdb_debugger, " \t");
	n = strlen(gdb_debugger) + strlen(pts) + strlen(elf) + 64;
	cmd = malloc(n);
	if (cmd == NULL)
		return -1;
	sprintf(cmd, "%.*s -ex 'target remote %s'%s%s%s", (int)(args - gdb_debugger),
		gdb_debugger, pts, args, elf[0] ? " " : "", elf);
	free(elf);
	fflush(stdout);
	fflush(stderr);
	gdb_child = fork();
	if (gdb_child < 0) {
		perror("debugger");
		return -1;
	}
	if (gdb_child == 0) {
		close(m);
		execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
		perror("debugger");
		_exit(127);
	}
	free(cmd);
	gdb_in = gdb_out = m;
	gdb_owned = 1;
	return 0;
}

/* the program stops before its first instruction */
static void
gdb_start(void)
{
	memset(gdb_bkpt, 0, sizeof gdb_bkpt);
	gdb_on = gdb_in >= 0;
	gdb_step = gdb_on;
}
