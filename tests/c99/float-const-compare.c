/* Comparisons of float constants fold to an int (tree.c foldop): they
 * read the unset integer operands and diagnosed "invalid float operator". */
#include <stdio.h>
int main(void){ int a = 0.0 == 0.0, b = 1.5 < 0.5, c = 2.0 >= 2.0f, d = 1 != 1.0; static int s = 3.0 > 2.0; printf("%d%d%d%d%d\n",a,b,c,d,s); return !(a&&!b&&c&&!d&&s); }
