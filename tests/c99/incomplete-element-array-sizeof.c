/* extern Mode m[N] declared while `Mode` is still an incomplete typedef; sizeof(m) later. */
#include <stdbool.h>
#include <stddef.h>
#include <time.h>
typedef struct Vix Vix;
typedef struct Mode Mode;
typedef struct Map Map;
enum VixMode { VIX_MODE_A, VIX_MODE_B, VIX_MODE_INVALID };
struct Mode {
	enum VixMode id;
	Mode *parent;
	Map *bindings;
	const char *name;
	void (*enter)(Vix*, Mode *old);
	void (*leave)(Vix*, Mode *new);
	void (*input)(Vix*, const char*, size_t);
	time_t idle_timeout;
	bool visual;
};
extern Mode vix_modes[VIX_MODE_INVALID];
#define LENGTH(x)  ((int)(sizeof (x) / sizeof *(x)))
int f(void){ int n = 0; for (int i = 0; i < LENGTH(vix_modes); i++) n++; return n; }
Mode vix_modes[] = { {0}, {1} };
int main(void){ return f() != 2; }
