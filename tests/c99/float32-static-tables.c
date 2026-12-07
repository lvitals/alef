/* `float` elements of static initializer lists are 4-byte singles (they used to be the low half of a double's bits) */
static const float t[4] = { 1.5f, -2.25f, 3.0f, 0.1f };
struct P { float a; float b; };
static const struct P p = { 1.25f, 2.5f };
int main(void){
	if(t[0] != 1.5f || t[1] != -2.25f || t[2] != 3.0f || t[3] != 0.1f) return 1;
	if(p.a != 1.25f || p.b != 2.5f) return 2;
	return 0;
}
