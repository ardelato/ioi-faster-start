/* Islands of Insight: faster start (ioi_faster_start.dll).
 *
 * Loaded at the game's start by the small X3DAudio1_7.dll beside it (loader.c). It applies the changes
 * below before the engine starts. Each is switched in ioi_faster_start.ini (beside this DLL, optional)
 * and reported in ioi_faster_start.log. Code patches are made in memory only, and only where the bytes
 * they expect are found, so another build of the game is left alone.
 * Built for IslandsofInsight-Win64-Shipping.exe, 98,763,776 bytes, 2026-05-25.
 *
 * Build: ./build.sh
 */
#include <windows.h>

static HANDLE g_log = INVALID_HANDLE_VALUE;
static char g_dir[MAX_PATH + 40];   /* folder of this DLL, with trailing backslash */

static void say(const char *text) {
    DWORD n;
    if (g_log == INVALID_HANDLE_VALUE) {                 /* after start-up: add to the log file */
        char path[MAX_PATH + 40];
        lstrcpyA(path, g_dir); lstrcatA(path, "ioi_faster_start.log");
        HANDLE f = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
        if (f == INVALID_HANDLE_VALUE) return;
        WriteFile(f, text, lstrlenA(text), &n, NULL); WriteFile(f, "\r\n", 2, &n, NULL); CloseHandle(f);
        return;
    }
    WriteFile(g_log, text, lstrlenA(text), &n, NULL); WriteFile(g_log, "\r\n", 2, &n, NULL);
}

/* ---- settings ---- */
static char g_ini[MAX_PATH + 40];
static int setting(const char *key, int fallback) { return GetPrivateProfileIntA("FasterStart", key, fallback, g_ini) != 0; }
static int on(const char *key) { return setting(key, 1); }
/* ---- code patches ---- */
static int same(const BYTE *at, const BYTE *want, int n) {
    for (int i = 0; i < n; i++) if (at[i] != want[i]) return 0;
    return 1;
}
static void put(BYTE *at, const BYTE *bytes, int n) {
    DWORD old;
    VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old);
    for (int i = 0; i < n; i++) at[i] = bytes[i];
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
}
static BYTE *emit64(BYTE *p, ULONGLONG v) { for (int i = 0; i < 8; i++) *p++ = (BYTE)(v >> (8 * i)); return p; }
/* Replace `n` bytes (12 or more) at `site` with a jump to `stub`; the rest become no-ops. */
static void jump_to(BYTE *site, int n, BYTE *stub) {
    BYTE code[32] = {0x48, 0xb8};                         /* mov rax,stub ; jmp rax */
    emit64(code + 2, (ULONGLONG)stub); code[10] = 0xff; code[11] = 0xe0;
    for (int i = 12; i < n; i++) code[i] = 0x90;
    put(site, code, n);
}
static BYTE *stub_page(void) { return VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); }

/* While a spawned puzzle loads its saved data the game reruns the actor's construction scripts
 * (RVA 0x14a90b3), and the caller reruns them again right after (RVA 0x144d727). Drop the first. */
static void rebuild_skip(BYTE *base) {
    static const BYTE want[6] = {0xff, 0x90, 0x28, 0x05, 0x00, 0x00};   /* call [rax+0x528] */
    static const BYTE nops[6] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    if (!same(base + 0x14a90b3, want, 6) || !same(base + 0x144d727, want, 6)) { say("rebuild skip: other build, skipped"); return; }
    put(base + 0x14a90b3, nops, 6);
    say("rebuild skip: applied");
}

/* The function at RVA 0x1493050 walks a map of soft references to dungeons for every puzzle, resolves
 * a copy of each and discards the result, so every puzzle searches each dungeon by name again. Write
 * the copy's resolved pointer and tag back to the map entry. */
static void dungeon_cache(BYTE *base) {
    static const BYTE want[12] = {0x48, 0x8d, 0x8d, 0xe8, 0x00, 0x00, 0x00, 0xe8, 0x29, 0x5c, 0xd7, 0xff};
    static const BYTE head[] = {
        0x48, 0x8b, 0x4d, 0xe0,                         /* mov rcx,[rbp-0x20]   the map's entries        */
        0x48, 0x63, 0x55, 0xfc,                         /* movsxd rdx,[rbp-4]   index of the entry       */
        0x48, 0x8d, 0x14, 0x92,                         /* lea rdx,[rdx+rdx*4]                           */
        0x48, 0xc1, 0xe2, 0x04,                         /* shl rdx,4            entries are 0x50 bytes   */
        0x48, 0x03, 0x11,                               /* add rdx,[rcx]                                 */
        0x48, 0x8b, 0x85, 0xe8, 0x00, 0x00, 0x00,       /* mov rax,[rbp+0xe8]   the copy's weak pointer  */
        0x48, 0x89, 0x42, 0x08,                         /* mov [rdx+8],rax                               */
        0x8b, 0x85, 0xf0, 0x00, 0x00, 0x00,             /* mov eax,[rbp+0xf0]   the copy's tag           */
        0x89, 0x42, 0x10,                               /* mov [rdx+0x10],eax                            */
        0x48, 0x8d, 0x8d, 0xe8, 0x00, 0x00, 0x00,       /* lea rcx,[rbp+0xe8]   the replaced call's arg  */
    };
    BYTE *site = base + 0x14935cb, *stub;
    if (!same(site, want, 12)) { say("dungeon cache: other build, skipped"); return; }
    if (!(stub = stub_page())) { say("dungeon cache: no memory, skipped"); return; }
    BYTE *p = stub;
    for (unsigned i = 0; i < sizeof head; i++) *p++ = head[i];
    *p++ = 0x48; *p++ = 0xb8; p = emit64(p, (ULONGLONG)(base + 0x1209200)); *p++ = 0xff; *p++ = 0xd0;   /* the replaced call */
    *p++ = 0x48; *p++ = 0xb8; p = emit64(p, (ULONGLONG)(base + 0x14935d7)); *p++ = 0xff; *p++ = 0xe0;   /* back to the loop  */
    jump_to(site, 12, stub);
    say("dungeon cache: applied");
}

/* In offline play the character's update (RVA 0x13736b0) starts a 15-second timer on its first tick
 * and takes the second loading screen down when it fires (RemoveFakeLoadingScreen, RVA 0x135d9c0);
 * the puzzle-spawning freezes all fall inside those 15 seconds on a fast PC, so the rest is waiting.
 * Make the timer short, and let the removal go ahead only once it has been called on time several
 * times in a row: while the game is still freezing the calls come late, the removal is skipped, and
 * the game starts the timer again on the next tick. */
static int g_smooth_calls = 6;
static int __attribute__((ms_abi)) may_remove_loading_screen(void) {
    static ULONGLONG last;
    static int streak;
    ULONGLONG now = GetTickCount64();
    streak = (last && now - last < 500) ? streak + 1 : 0;
    last = now;
    return streak >= g_smooth_calls;
}
static void loading_screen(BYTE *base, float poll_seconds) {
    static const BYTE want_timer[15] = {0xf3, 0x0f, 0x10, 0x1d, 0x57, 0xf0, 0xf4, 0x02,     /* movss xmm3,[15.0]  */
                                        0x4c, 0x8d, 0x85, 0x30, 0x01, 0x00, 0x00};          /* lea r8,[rbp+0x130] */
    static const BYTE want_entry[13] = {0x48, 0x89, 0x5c, 0x24, 0x08,                       /* mov [rsp+8],rbx    */
                                        0x57,                                               /* push rdi           */
                                        0x48, 0x83, 0xec, 0x20,                             /* sub rsp,0x20       */
                                        0x48, 0x8b, 0xd9};                                  /* mov rbx,rcx        */
    BYTE *timer = base + 0x1373e01, *entry = base + 0x135d9c0, *stub;
    if (!same(timer, want_timer, 15) || !same(entry, want_entry, 13)) { say("loading screen: other build, skipped"); return; }
    if (poll_seconds < 0.05f) poll_seconds = 0.05f;      /* 0 would cancel the timer instead */
    if (!(stub = stub_page())) { say("loading screen: no memory, skipped"); return; }
    /* the timer's rate */
    BYTE *p = stub, *rate_stub = stub;
    *p++ = 0xf3; *p++ = 0x0f; *p++ = 0x10; *p++ = 0x1d;  /* movss xmm3,[rip+rel]  our rate */
    BYTE *rel = p; p += 4;
    for (int i = 8; i < 15; i++) *p++ = want_timer[i];   /* the replaced lea               */
    *p++ = 0x48; *p++ = 0xb8; p = emit64(p, (ULONGLONG)(base + 0x1373e10)); *p++ = 0xff; *p++ = 0xe0;
    *(int *)rel = (int)(p - (rel + 4));
    *(float *)p = poll_seconds; p += 4;
    /* the gate in front of RemoveFakeLoadingScreen */
    BYTE *gate_stub = p;
    *p++ = 0x51;                                          /* push rcx            */
    *p++ = 0x48; *p++ = 0x83; *p++ = 0xec; *p++ = 0x20;   /* sub rsp,0x20        */
    *p++ = 0x48; *p++ = 0xb8; p = emit64(p, (ULONGLONG)(void *)may_remove_loading_screen);
    *p++ = 0xff; *p++ = 0xd0;                             /* call rax            */
    *p++ = 0x48; *p++ = 0x83; *p++ = 0xc4; *p++ = 0x20;   /* add rsp,0x20        */
    *p++ = 0x59;                                          /* pop rcx             */
    *p++ = 0x85; *p++ = 0xc0;                             /* test eax,eax        */
    *p++ = 0x75; *p++ = 0x01;                             /* jnz +1              */
    *p++ = 0xc3;                                          /* ret: not yet        */
    for (int i = 0; i < 13; i++) *p++ = want_entry[i];    /* the replaced start  */
    *p++ = 0x48; *p++ = 0xb8; p = emit64(p, (ULONGLONG)(base + 0x135d9cd)); *p++ = 0xff; *p++ = 0xe0;
    jump_to(entry, 13, gate_stub);
    jump_to(timer, 15, rate_stub);
    say("loading screen: applied");
}

/* The game ships Unreal's OpenXR plugin switched on although it has no VR mode. At start the plugin
 * tries three times to create an OpenXR instance (RVA 0x10e3810); with SteamVR registered as the
 * runtime but not running, each try takes over 5 seconds to fail. Answer "no VR" at once. */
static void vr_check(BYTE *base) {
    static const BYTE want[8] = {0x4c, 0x8b, 0xdc, 0x55, 0x49, 0x8d, 0xab, 0xd8};
    static const BYTE no[3] = {0x31, 0xc0, 0xc3};         /* xor eax,eax ; ret */
    if (!same(base + 0x10e3810, want, 8)) { say("vr check: other build, skipped"); return; }
    put(base + 0x10e3810, no, 3);
    say("vr check: applied");
}

/* ---- things done from inside the running game: the physics setting, entering the world ---- */
/* The start screen (widget class WBP_ChooseGameType_C) fades in behind a photosensitivity warning for
 * about 9 seconds before its buttons show. With AutoEnter on, a call placed at the top of the engine's
 * per-frame function (RVA 0x870040) looks for that screen and, 1.5 seconds after it first exists, runs
 * the screen's own Play Offline handler. (On the very first frame that crashed the game.) */
typedef struct { int index, number; } Name;
typedef void __attribute__((ms_abi)) (*MakeName)(Name *, const WCHAR *, int);   /* the game's name maker, RVA 0x172fdb0 */
static BYTE *g_base;
static int g_enter_done;

/* The first live object of the class with this name; `defaults` picks the class's default object. */
static BYTE *find_object(Name cls, int defaults) {
    int count = *(int *)(g_base + 0x5a5a2c4);                 /* GUObjectArray: number of objects   */
    BYTE **chunks = *(BYTE ***)(g_base + 0x5a5a2b0);          /* ... and its chunks of 0x10000 items */
    if (!chunks) return NULL;
    for (int i = 0; i < count; i++) {
        BYTE *chunk = chunks[i >> 16];
        if (!chunk) continue;
        BYTE *obj = *(BYTE **)(chunk + (i & 0xffff) * 0x18);
        if (!obj || !(*(DWORD *)(obj + 8) & 0x10) != !defaults) continue;
        BYTE *its_class = *(BYTE **)(obj + 0x10);
        if (its_class && ((Name *)(its_class + 0x18))->index == cls.index && ((Name *)(its_class + 0x18))->number == cls.number) return obj;
    }
    return NULL;
}

/* The first physics step after thousands of puzzles spawn spends seconds in PhysX's default
 * broadphase. Unreal's other one, which splits the world into regions, doesn't. The game takes the
 * choice from its physics settings object when it sets a world's physics up, so fill it in there, in
 * memory, before the main map loads. Nothing is written to the player's Engine.ini. */
#pragma pack(push, 1)
typedef struct { float min[3], max[3]; BYTE valid, pad[3]; } Box;
typedef struct { BYTE on_client, on_server, outer_bounds, pad; Box bounds, outer; unsigned subdivs; } Broadphase;
#pragma pack(pop)
static int g_want_physics, g_physics_done;
static void physics_in_memory(void) {
    Name cls;
    ((MakeName)(g_base + 0x172fdb0))(&cls, L"PhysicsSettings", 1);
    BYTE *settings = find_object(cls, 1);
    if (!settings) return;
    g_physics_done = 1;
    Broadphase *b = (Broadphase *)(settings + 0x158);
    if (b->on_client > 1 || b->on_server > 1 || b->outer_bounds > 1 || b->bounds.valid > 1 || b->outer.valid > 1 || b->subdivs > 256) {
        say("physics setting: settings object looks different, skipped"); return;
    }
    static const Broadphase want = {1, 1, 1, 0,
        {{-160000.0f, -80000.0f, -250000.0f}, {120000.0f, 150000.0f, 200000.0f}, 1, {0}},
        {{-1000000.0f, -1000000.0f, -500000.0f}, {1000000.0f, 1000000.0f, 1000000.0f}, 1, {0}}, 16};
    *b = want;
    say("physics setting: applied");
}

static void __attribute__((ms_abi)) each_frame(void) {
    static ULONGLONG first_frame, last_look, seen_at;
    typedef void *__attribute__((ms_abi)) (*FindFunction)(void *, Name);
    typedef void __attribute__((ms_abi)) (*ProcessEvent)(void *, void *, void *);
    if (g_enter_done && g_physics_done) return;
    ULONGLONG now = GetTickCount64();
    if (!first_frame) first_frame = now;
    if (now - first_frame > 60000) { g_enter_done = g_physics_done = 1; return; }   /* never showed up: leave it alone */
    if (g_want_physics && !g_physics_done) physics_in_memory();
    if (g_enter_done) return;
    if (now - last_look < 250) return;
    last_look = now;
    MakeName make_name = (MakeName)(g_base + 0x172fdb0);
    Name cls, handler;
    make_name(&cls, L"WBP_ChooseGameType_C", 1);
    void *screen = find_object(cls, 0);
    if (!screen) { seen_at = 0; return; }
    if (!seen_at) seen_at = now;
    if (now - seen_at < 1500) return;
    g_enter_done = 1;
    make_name(&handler, L"BndEvt__WBP_ChooseGameType_WBP_PlayGameBarPrimary_Short_1_K2Node_ComponentBoundEvent_9_OnClicked__DelegateSignature", 1);
    void *function = ((FindFunction)(g_base + 0x193d020))(screen, handler);
    if (function) (*(ProcessEvent *)(*(BYTE **)screen + 0x220))(screen, function, NULL);
}

static void frame_hook(BYTE *base, int enter) {
    static const BYTE want[17] = {0x48, 0x89, 0x4c, 0x24, 0x08, 0x55, 0x53, 0x56, 0x57,       /* mov [rsp+8],rcx; push rbp,rbx,rsi,rdi */
                                  0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57};             /* push r12..r15                         */
    static const BYTE want_find[5] = {0xe8, 0x1d, 0x32, 0x38, 0x00};      /* the call to the function finder */
    static const BYTE want_name[5] = {0xe9, 0x17, 0x7a, 0x05, 0x01};      /* a jump to the name maker        */
    static const BYTE want_event[7] = {0x48, 0x8b, 0x98, 0x20, 0x02, 0x00, 0x00};   /* ProcessEvent's slot  */
    BYTE *site = base + 0x870040, *stub;
    if (!same(site, want, 17) || !same(base + 0x15b9dfe, want_find, 5) || !same(base + 0x6d8394, want_name, 5) || !same(base + 0x15b9df7, want_event, 7)) {
        say("physics setting and auto enter: other build, skipped"); return;
    }
    if (!(stub = stub_page())) { say("physics setting and auto enter: no memory, skipped"); return; }
    g_base = base; g_enter_done = !enter;
    BYTE *p = stub;
    static const BYTE save[] = {0x51, 0x52, 0x41, 0x50, 0x41, 0x51,        /* push rcx, rdx, r8, r9 */
                                0x48, 0x83, 0xec, 0x28};                   /* sub rsp,0x28          */
    static const BYTE restore[] = {0x48, 0x83, 0xc4, 0x28,                 /* add rsp,0x28          */
                                   0x41, 0x59, 0x41, 0x58, 0x5a, 0x59};    /* pop r9, r8, rdx, rcx  */
    for (unsigned i = 0; i < sizeof save; i++) *p++ = save[i];
    *p++ = 0x48; *p++ = 0xb8; p = emit64(p, (ULONGLONG)(void *)each_frame);
    *p++ = 0xff; *p++ = 0xd0;                             /* call rax     */
    for (unsigned i = 0; i < sizeof restore; i++) *p++ = restore[i];
    for (int i = 0; i < 17; i++) *p++ = want[i];          /* the replaced start */
    *p++ = 0x48; *p++ = 0xb8; p = emit64(p, (ULONGLONG)(base + 0x870051)); *p++ = 0xff; *p++ = 0xe0;
    jump_to(site, 17, stub);
    say(enter ? "auto enter: on" : "auto enter: off");
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    DWORD n = GetModuleFileNameA(self, g_dir, MAX_PATH);
    while (n && g_dir[n - 1] != '\\') n--;
    g_dir[n] = 0;
    char path[MAX_PATH + 40];
    lstrcpyA(path, g_dir); lstrcatA(path, "ioi_faster_start.log");
    g_log = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL);
    lstrcpyA(g_ini, g_dir); lstrcatA(g_ini, "ioi_faster_start.ini");
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    g_want_physics = on("PhysicsSetting");
    if (!g_want_physics) { g_physics_done = 1; say("physics setting: off"); }
    if (on("SkipVRCheck")) vr_check(base); else say("vr check: off");
    if (on("SkipRebuild")) rebuild_skip(base); else say("rebuild skip: off");
    if (on("DungeonCache")) dungeon_cache(base); else say("dungeon cache: off");
    if (on("LoadingScreen")) loading_screen(base, 0.2f); else say("loading screen: off");
    if (g_want_physics || setting("AutoEnter", 0)) frame_hook(base, setting("AutoEnter", 0)); else say("auto enter: off");
    if (g_log != INVALID_HANDLE_VALUE) { CloseHandle(g_log); g_log = INVALID_HANDLE_VALUE; }
    return TRUE;
}
