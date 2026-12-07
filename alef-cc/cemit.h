/*
#include <stdio.h>
 * This file does not exist in Plan9-Archive/alef. Private interface
 * between codegen_c.c (the hooks the rest of the frontend calls -
 * gendata()/fungen()/objfile()/sfile(), matching each native
 * backend's own entry points) and cemit.c (the actual C99 text
 * emitter behind them - genuinely new code, with no per-architecture
 * original to port from).
 */
void	cemit_init(void);
void	cemit_finish(char *path);
void	cemit_global(Node *n);
void	cemit_extern(Node *n);
void	cemit_func(Node *name, Node *body);
