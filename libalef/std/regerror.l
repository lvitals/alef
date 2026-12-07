#include <alef.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <regexp.h>

void
regerror(byte *s)
{
	byte buf[132];

	strcpy(buf, "regerror: ");
	strcat(buf, s);
	strcat(buf, "\n");
	write(2, buf, strlen(buf));
	exits("regerr");
}
