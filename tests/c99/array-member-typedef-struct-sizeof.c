/* sizeof of an array member whose element is a typedef-declared-before-definition struct. */
typedef struct Mode Mode;
typedef struct Win Win;
struct Mode { int id; Mode *p; };
enum { N = 3 };
struct Win { Mode modes[N]; Win *w; };
#define LENGTH(x) ((int)(sizeof(x)/sizeof *(x)))
int f(Win *w){ return LENGTH(w->modes);}
int main(void){ Win w; return f(&w)!=3; }
