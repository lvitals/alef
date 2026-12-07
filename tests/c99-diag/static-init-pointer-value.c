/* The value of a pointer object is not a constant in a static
 * initializer (its address would be): rejected, as gcc does. */
extern const unsigned char *data;
const unsigned char *const table[] = { data };
int main(void){return 0;}
