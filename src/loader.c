/* Islands of Insight: faster start, the loader (X3DAudio1_7.dll).
 *
 * The game loads X3DAudio1_7.dll at start and uses two functions from it. This file stands in for it:
 * placed beside the game's exe it is found first, passes both calls on to the real DLL in the Windows
 * system folder, and loads ioi_faster_start.dll from its own folder. If that DLL isn't there, the game
 * just runs as usual.
 *
 * Build: ./build.sh
 */
#include <windows.h>

void *ioi_real_X3DAudioCalculate, *ioi_real_X3DAudioInitialize;
__asm__(".text\n"
        ".globl X3DAudioCalculate\nX3DAudioCalculate:\n  jmp *ioi_real_X3DAudioCalculate(%rip)\n"
        ".globl X3DAudioInitialize\nX3DAudioInitialize:\n  jmp *ioi_real_X3DAudioInitialize(%rip)\n");

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    char path[MAX_PATH + 40];
    UINT n = GetSystemDirectoryA(path, MAX_PATH);
    if (!n) return FALSE;
    lstrcpyA(path + n, "\\X3DAudio1_7.dll");
    HMODULE real = LoadLibraryA(path);
    if (!real) return FALSE;                              /* without the real DLL the game can't run */
    ioi_real_X3DAudioCalculate = (void *)GetProcAddress(real, "X3DAudioCalculate");
    ioi_real_X3DAudioInitialize = (void *)GetProcAddress(real, "X3DAudioInitialize");
    if (!ioi_real_X3DAudioCalculate || !ioi_real_X3DAudioInitialize) return FALSE;
    n = GetModuleFileNameA(self, path, MAX_PATH);
    while (n && path[n - 1] != '\\') n--;
    lstrcpyA(path + n, "ioi_faster_start.dll");
    LoadLibraryA(path);                                   /* missing or failing: carry on without it */
    return TRUE;
}
