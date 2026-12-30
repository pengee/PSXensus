#pragma once
/* lightrec's plugin.c registers SIGPIPE unless _WIN32 is defined - and we compile the engine as for
 * a small Unix (-U_WIN32), so the registration stands. CE never delivers SIGPIPE; libc.c's signal()
 * is a no-op, which also saves us the exit-as-handler landmine. */
#define SIGPIPE 13
void (*signal(int sig, void (*func)(int)))(int);
