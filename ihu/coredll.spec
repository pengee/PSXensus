# coredll functions on top of ihu/openihu/spec/coredll.spec. Homebrew uses this one on a car.
@dll COREDLL.dll
BOOL MoveFileW(LPCWSTR from, LPCWSTR to);
void GetSystemTime(void *st);
int FlushInstructionCache(void *hProcess, const void *base, unsigned size);
long InterlockedExchange(long *target, long value);
void *VirtualAlloc(void *address, unsigned size, unsigned allocation_type, unsigned protect);
int VirtualFree(void *address, unsigned size, unsigned free_type);
