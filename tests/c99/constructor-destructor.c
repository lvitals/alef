/* __attribute__((constructor)) runs before main, in order, the attribute
 * on the definition or on a prototype, a priority accepted; a
 * destructor runs after main returns (it turns main's 3 into 0). */
#include <unistd.h>
static int order[2], n;
__attribute__((constructor)) static void first(void){ order[n++] = 1; }
static void second(void) __attribute__((__constructor__(200)));
static void second(void){ order[n++] = 2; }
__attribute__((destructor)) static void last(void){ _exit(n == 9 ? 0 : 4); }
int main(void){
  if(n != 2 || order[0] != 1 || order[1] != 2)
    return 1;
  n = 9;
  return 3;
}
