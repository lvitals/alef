/*
 * CP/M console runtime, Z80 family: print's %f %e %g (%E %G), with a
 * precision (6 when none), a field width and the '-' and '0' flags.
 *
 * A member of its own, so that the soft-float runtime it needs comes
 * only with a program that prints a float: the code generator refers
 * to __z80_fltused wherever a float is passed to a function with a
 * variable argument list, and this member defines it. Its
 * __cpm_fmtflt replaces the weak one of the BDOS glue.
 *
 * The value is scaled into [1, 10) by tens and its digits taken one by
 * one: exact for the values a decimal literal of a few digits names,
 * within a unit or two of the last of 17 places otherwise.
 */
extern void __cpm_putch(int);
extern void __cpm_putpad(int, int);

int __z80_fltused;

enum { Maxdig = 18 };

static int
fltinf(float v)
{
	return v > 1.7976931348623157e308;
}

/* v (> 0, finite) into [1, 10): v = m * 10^e */
static float
scale(float v, int *e)
{
	*e = 0;
	while(v >= 10.0) {
		v = v / 10.0;
		*e = *e + 1;
	}
	while(v < 1.0) {
		v = v * 10.0;
		*e = *e - 1;
	}
	return v;
}

/* n (<= Maxdig) digits of m in [1, 10), rounded at the last: into d,
 * the exponent carried in *e when the rounding makes it 10 */
static void
digits(float m, int n, byte *d, int *e)
{
	float r;
	int i, k;

	r = 5.0;
	for(i = 0; i < n; i++)
		r = r / 10.0;
	m = m + r;
	if(m >= 10.0) {
		m = m / 10.0;
		*e = *e + 1;
	}
	for(i = 0; i < n; i++) {
		k = (int)m;
		if(k > 9)
			k = 9;
		d[i] = '0' + k;
		m = (m - k) * 10.0;
	}
}

/* %g: the fraction's trailing zeros dropped, and its point with them */
static int
trim(byte *out, int len, int fprec)
{
	if(fprec <= 0)
		return len;
	while(out[len - 1] == '0')
		len--;
	if(out[len - 1] == '.')
		len--;
	return len;
}

int
__cpm_fmtflt(float *vp, int verb, int width, int prec, int left, int zero)
{
	byte out[64], d[Maxdig];
	float v, m;
	int neg, e, n, i, k, len, exp, upper, g, fprec, sig;

	upper = verb == 'E' || verb == 'G';
	if(upper)
		verb = verb + ('a' - 'A');
	if(prec < 0)
		prec = 6;
	if(prec > Maxdig - 1)
		prec = Maxdig - 1;
	v = *vp;
	neg = v < 0.0;
	if(neg)
		v = -v;
	len = 0;
	if(neg)
		out[len++] = '-';
	if(v != v || fltinf(v)) {
		/* NaN compares unequal to itself */
		if(v != v) {
			out[len++] = upper ? 'N' : 'n';
			out[len++] = upper ? 'A' : 'a';
			out[len++] = upper ? 'N' : 'n';
		} else {
			out[len++] = upper ? 'I' : 'i';
			out[len++] = upper ? 'N' : 'n';
			out[len++] = upper ? 'F' : 'f';
		}
		zero = 0;
	} else {
		e = 0;
		m = 0.0;
		if(v != 0.0)
			m = scale(v, &e);
		g = verb == 'g';
		if(g) {
			if(prec == 0)
				prec = 1;
			sig = prec;
		} else if(verb == 'e')
			sig = prec + 1;
		else
			sig = e + 1 + prec;
		if(sig > Maxdig)
			sig = Maxdig;
		n = 0;
		if(sig > 0) {
			/* a carry to 10 leaves "10...": the places it adds are 0 */
			n = sig;
			digits(m, n, d, &e);
		} else if(sig == 0 && m >= 5.0) {
			/* rounds up to one unit of the last place */
			d[0] = '1';
			n = 1;
			e = e + 1;
		}
		if(v == 0.0)
			e = 0;
		fprec = prec;
		if(g) {
			if(e < -4 || e >= prec) {
				verb = 'e';
				fprec = prec - 1;
			} else {
				verb = 'f';
				fprec = prec - 1 - e;
			}
		}
		if(verb == 'e') {
			out[len++] = n > 0 ? d[0] : '0';
			if(fprec > 0)
				out[len++] = '.';
			for(i = 1; i <= fprec; i++)
				out[len++] = i < n ? d[i] : '0';
			if(g)
				len = trim(out, len, fprec);
			out[len++] = upper ? 'E' : 'e';
			exp = e;
			if(exp < 0) {
				out[len++] = '-';
				exp = -exp;
			} else
				out[len++] = '+';
			if(exp >= 100)
				out[len++] = '0' + exp / 100;
			out[len++] = '0' + exp / 10 % 10;
			out[len++] = '0' + exp % 10;
		} else {
			if(e < 0)
				out[len++] = '0';
			for(i = 0; i <= e; i++)
				out[len++] = i < n ? d[i] : '0';
			if(fprec > 0)
				out[len++] = '.';
			for(i = 1; i <= fprec; i++) {
				k = e + i;
				out[len++] = k >= 0 && k < n ? d[k] : '0';
			}
			if(g)
				len = trim(out, len, fprec);
		}
	}
	if(!left && !zero)
		__cpm_putpad(width - len, ' ');
	i = 0;
	if(!left && zero) {
		if(neg) {
			__cpm_putch('-');
			i = 1;
		}
		__cpm_putpad(width - len, '0');
	}
	for(; i < len; i++)
		__cpm_putch(out[i]);
	if(left)
		__cpm_putpad(width - len, ' ');
	return 1;
}
