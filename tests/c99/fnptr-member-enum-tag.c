/* Function-pointer struct members open a c_param_bind() paramscope;
 * applytype() must close it so a following file-scope enum tag is not
 * registered at the wrong depth and then orphaned. */
typedef struct Host Host;
typedef struct Ops Ops;

struct Ops {
	void (*enter)(Host *h, Ops *old);
	void (*input)(Host *h, const char *s, unsigned long n);
};

enum Phase {
	PHASE_NONE,
	PHASE_READY,
};

struct Host {
	enum Phase phase;
};

int main(void)
{
	struct Host h;

	h.phase = PHASE_NONE;
	return h.phase == PHASE_NONE ? 0 : 1;
}
