/* PSXensus-authored (our license, not compiler-rt's): compiler-rt's __aeabi_* entries for the
 * single-precision helpers and all six comparisons are emitted through COMPILER_RT_ALIAS, which
 * int_lib.h deliberately empties on COFF. The names live on here as plain forwards to the very
 * same bodies, with the ARM EABI bool convention (1/0) that GCC's libgcc carries and that
 * lightning's generated swf sequences branch on.
 *
 * Reachability: none in practice - the PSX guest is ARMv1-era and lightrec never emits a float
 * operation, so lightning's swf tables (which take these addresses) never dispatch. They exist
 * to link lightning's table and to be right if ever reached with ordered operands; NaN answers
 * follow the underlying compiler-rt primitives. */

float __subsf3(float a, float b);      float __mulsf3(float a, float b);
float __divsf3(float a, float b);
double __subdf3(double a, double b);   double __muldf3(double a, double b);
double __divdf3(double a, double b);
int __lesf2(float a, float b);         int __gesf2(float a, float b);
int __unordsf2(float a, float b);
int __ledf2(double a, double b);       int __gedf2(double a, double b);
int __unorddf2(double a, double b);

float __aeabi_fsub(float a, float b) { return __subsf3(a, b); }
float __aeabi_fmul(float a, float b) { return __mulsf3(a, b); }
float __aeabi_fdiv(float a, float b) { return __divsf3(a, b); }
double __aeabi_dsub(double a, double b) { return __subdf3(a, b); }
double __aeabi_dmul(double a, double b) { return __muldf3(a, b); }
double __aeabi_ddiv(double a, double b) { return __divdf3(a, b); }

/* the compiler-rt comparison primitives return -1/0/1 for below/equal/above of their <=/>= tests */
int __aeabi_fcmplt(float a, float b) { return __lesf2(a, b) < 0; }
int __aeabi_fcmple(float a, float b) { return __lesf2(a, b) <= 0; }
int __aeabi_fcmpeq(float a, float b) { return __lesf2(a, b) == 0; }
int __aeabi_fcmpge(float a, float b) { return __gesf2(a, b) >= 0; }
int __aeabi_fcmpgt(float a, float b) { return __gesf2(a, b) > 0; }
int __aeabi_fcmpun(float a, float b) { return __unordsf2(a, b); }

int __aeabi_dcmplt(double a, double b) { return __ledf2(a, b) < 0; }
int __aeabi_dcmple(double a, double b) { return __ledf2(a, b) <= 0; }
int __aeabi_dcmpeq(double a, double b) { return __ledf2(a, b) == 0; }
int __aeabi_dcmpge(double a, double b) { return __gedf2(a, b) >= 0; }
int __aeabi_dcmpgt(double a, double b) { return __gedf2(a, b) > 0; }
int __aeabi_dcmpun(double a, double b) { return __unorddf2(a, b); }

/* the conversion members, same COFF alias gap: these bodies are exact, so the forwards are exact */
float __floatsisf(int a);           double __floatsidf(int a);
int __fixsfsi(float a);             int __fixdfsi(double a);
double __extendsfdf2(float a);      float __truncdfsf2(double a);

float __aeabi_i2f(int a) { return __floatsisf(a); }
double __aeabi_i2d(int a) { return __floatsidf(a); }
int __aeabi_f2iz(float a) { return __fixsfsi(a); }
int __aeabi_d2iz(double a) { return __fixdfsi(a); }
double __aeabi_f2d(float a) { return __extendsfdf2(a); }
float __aeabi_d2f(double a) { return __truncdfsf2(a); }
