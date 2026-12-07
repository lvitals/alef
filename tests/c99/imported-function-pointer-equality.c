/* The address of a library function is one value, whether stored in data
 * at start-up or taken in code, and it calls the function. */
#include <stdio.h>
#include <string.h>
static int (*fstrncmp)(const char *, const char *, size_t) = strncmp;
int (*gp)(const char *) = puts;
int main(void){
  int (*lp)(const char *, const char *, size_t) = strncmp;
  return fstrncmp == strncmp && lp == fstrncmp && gp == puts &&
    fstrncmp("ab", "ac", 1) == 0 && lp("ab", "ac", 2) < 0 ? 0 : 1;
}
