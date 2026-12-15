/*
 * ARM probe: links the engine for the printer's CPU (Cortex-M4F) with empty stubs where the
 * board code will go, only to measure code size and static RAM (make arm-probe). It never
 * runs. main() takes the same path as the PC test, so the same code is kept.
 */
#include "brender.h"
#include "harness/config.h"
#include "harness/hooks.h"
#include "harness/os.h"

#include "carma_port.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

unsigned carma_frame_ms = 40;
unsigned carma_frame_count;

extern int Harness_Init(int* argc, char* argv[]);
extern void Harness_Quit(void);
extern int original_main(int pArgc, char* pArgv[]);

void BR_CALLBACK _BrBeginHook(void) {
    struct br_device* BR_EXPORT BrDrv1SoftPrimBegin(char* arguments);
    struct br_device* BR_EXPORT BrDrv1SoftRendBegin(char* arguments);
    struct br_device* BR_EXPORT BrDrv1VirtualFramebufferBegin(char* arguments);

    BrDevAddStatic(NULL, BrDrv1SoftPrimBegin, NULL);
    BrDevAddStatic(NULL, BrDrv1SoftRendBegin, NULL);
    BrDevAddStatic(NULL, BrDrv1VirtualFramebufferBegin, NULL);
}

void BR_CALLBACK _BrEndHook(void) {
}

/* ---- platform: nothing ------------------------------------------------------------------ */
static br_uint_32 keys[8];
static void P_void(void) {
}
static void P_keys(br_uint_32* b) {
    memcpy(b, keys, sizeof(keys));
}
static int P_mouse(int* a, int* b) {
    *a = *b = 0;
    return 0;
}
static void P_handler(void (*f)(void)) {
    (void)f;
}
static void P_sleep(br_uint_32 ms) {
    (void)ms;
}
static br_uint_32 P_ticks(void) {
    return 0;
}
static int P_err(char* t, char* m) {
    (void)t;
    (void)m;
    return 0;
}
static void P_window(const char* t, int w, int h, tHarness_window_type y) {
    (void)t;
    (void)w;
    (void)h;
    (void)y;
}
static void P_swap(br_pixelmap* p) {
    (void)p;
}
static void P_pal(br_colour e[256]) {
    (void)e;
}
static int P_pos(void* h, int x, int y, int w, int hh) {
    (void)h;
    (void)x;
    (void)y;
    (void)w;
    (void)hh;
    return 0;
}
static int P_cursor(int s) {
    (void)s;
    return 0;
}
static void P_view(int* x, int* y, float* w, float* h) {
    *x = *y = 0;
    *w = *h = 1.0f;
}
static int P_init(tHarness_platform* p) {
    memset(p, 0, sizeof(*p));
    p->ProcessWindowMessages = P_void;
    p->Sleep = P_sleep;
    p->GetTicks = P_ticks;
    p->ShowCursor = P_cursor;
    p->SetWindowPos = P_pos;
    p->DestroyWindow = P_void;
    p->SetKeyHandler = P_handler;
    p->GetKeyboardState = P_keys;
    p->GetMousePosition = P_mouse;
    p->GetMouseButtons = P_mouse;
    p->ShowErrorMessage = P_err;
    p->CreateWindow_ = P_window;
    p->Swap = P_swap;
    p->PaletteChanged = P_pal;
    p->GetViewport = P_view;
    return 0;
}
const tPlatform_bootstrap CARMA_bootstrap = { "carma", "probe", ePlatform_cap_software, P_init };

/* ---- OS layer: nothing ------------------------------------------------------------------ */
void OS_InstallSignalHandler(char* n) {
    (void)n;
}
void OS_RemoveSignalHandler(void) {
}
char* OS_GetFirstFileInDirectory(char* path) {
    (void)path;
    return NULL;
}
char* OS_GetNextFileInDirectory(void) {
    return NULL;
}
FILE* OS_fopen(const char* pathname, const char* mode) {
    return fopen(pathname, mode);
}
size_t OS_ConsoleReadPassword(char* b, size_t l) {
    (void)b;
    (void)l;
    return 0;
}
char* OS_Dirname(const char* path) {
    (void)path;
    return ".";
}
char* OS_Basename(const char* path) {
    return (char*)path;
}
char* OS_GetWorkingDirectory(char* argv0) {
    (void)argv0;
    return NULL;
}
int OS_GetPrefPath(char* dest, char* name) {
    (void)dest;
    (void)name;
    return -1;
}
int OS_GetAdapterAddress(char* name, void* a) {
    (void)name;
    (void)a;
    return 0;
}
int OS_InitSockets(void) {
    return -1;
}
void OS_CleanupSockets(void) {
}
int OS_GetLastSocketError(void) {
    return 0;
}
int OS_SetSocketNonBlocking(int s) {
    (void)s;
    return -1;
}
int OS_CloseSocket(int s) {
    (void)s;
    return 0;
}

/* ---- BRender's loadable driver images (core/host/himage.c has them for Windows/Linux only) */
void* HostImageLoad(char* name) {
    (void)name;
    return NULL;
}
void HostImageUnload(void* image) {
    (void)image;
}
void* HostImageLookupName(void* img, char* name, br_uint_32 hint) {
    (void)img;
    (void)name;
    (void)hint;
    return NULL;
}
void* HostImageLookupOrdinal(void* img, br_uint_32 ordinal) {
    (void)img;
    (void)ordinal;
    return NULL;
}

/* ---- C library: newlib system calls that harness.c and stdio need ---------------------- */
int chdir(const char* p) {
    (void)p;
    return -1;
}
char* getcwd(char* b, size_t n) {
    (void)b;
    (void)n;
    return NULL;
}
int access(const char* p, int m) {
    (void)p;
    (void)m;
    return -1;
}
int _close(int f) {
    (void)f;
    return -1;
}
int _fstat(int f, struct stat* s) {
    (void)f;
    s->st_mode = S_IFCHR;
    return 0;
}
int _isatty(int f) {
    (void)f;
    return 1;
}
int _lseek(int f, int p, int d) {
    (void)f;
    (void)p;
    (void)d;
    return 0;
}
int _read(int f, char* p, int n) {
    (void)f;
    (void)p;
    (void)n;
    return 0;
}
int _write(int f, char* p, int n) {
    (void)f;
    (void)p;
    return n;
}
int _open(const char* n, int f, int m) {
    (void)n;
    (void)f;
    (void)m;
    return -1;
}
int _getpid(void) {
    return 1;
}
int _kill(int p, int s) {
    (void)p;
    (void)s;
    return -1;
}
void _exit(int c) {
    (void)c;
    for (;;) {
    }
}
int _unlink(const char* n) {
    (void)n;
    return -1;
}
int _link(const char* a, const char* b) {
    (void)a;
    (void)b;
    return -1;
}
int _gettimeofday(void* tv, void* tz) {
    (void)tv;
    (void)tz;
    return -1;
}
int _stat(const char* n, struct stat* s) {
    (void)n;
    (void)s;
    return -1;
}
int mkdir(const char* p, mode_t m) {
    (void)p;
    (void)m;
    return -1;
}
extern char __heap_start[], __heap_end[];
void* _sbrk(int incr) {
    static char* brk = __heap_start;
    char* prev = brk;
    if (brk + incr > __heap_end) {
        errno = ENOMEM;
        return (void*)-1;
    }
    brk += incr;
    return prev;
}

int main(void) {
    static char* argv[] = { "carma", "--platform", "carma", "-nosound", "-noreplay", "-nocutscenes", NULL };
    int argc = 6;
    if (Harness_Init(&argc, argv) != 0) {
        return 1;
    }
    original_main(argc, argv);
    Harness_Quit();
    return 0;
}
