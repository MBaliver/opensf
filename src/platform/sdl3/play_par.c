/* Rows of a picture shared out to a few threads (the zoomed-out view, up to 64 times the screen's pixels).
 * The threads live as long as the program and sleep between calls; the caller works too. One caller at a time. */
#include <SDL3/SDL.h>

#include "play.h"

enum { PAR_MAX = 15, PAR_BAND = 64 };

static struct {
    int n, h; /* helper threads; -1: none could be made */
    int step; /* rows, or items, taken at a time */
    SDL_Semaphore *go, *done;
    SDL_AtomicInt next;
    void (*job)(void *, int, int);
    void *arg;
} g_par;

static void par_work(void) {
    for (;;) {
        int y = SDL_AddAtomicInt(&g_par.next, g_par.step);
        if (y >= g_par.h) return;
        g_par.job(g_par.arg, y, y + g_par.step < g_par.h ? y + g_par.step : g_par.h);
    }
}

static int SDLCALL par_thread(void *unused) {
    (void)unused;
    for (;;) {
        SDL_WaitSemaphore(g_par.go);
        par_work();
        SDL_SignalSemaphore(g_par.done);
    }
    return 0;
}

static void par_start(void) {
    int want = SDL_GetNumLogicalCPUCores() - 1;
    if (want > PAR_MAX) want = PAR_MAX;
    g_par.go = SDL_CreateSemaphore(0);
    g_par.done = SDL_CreateSemaphore(0);
    for (int i = 0; g_par.go && g_par.done && i < want; i++) {
        SDL_Thread *t = SDL_CreateThread(par_thread, "rows", NULL);
        if (!t) break;
        SDL_DetachThread(t);
        g_par.n++;
    }
    if (g_par.n == 0) g_par.n = -1;
}

static void par_run(int h, int step, void (*job)(void *arg, int y0, int y1), void *arg) {
    if (g_par.n == 0) par_start();
    if (g_par.n < 0 || h <= step) { job(arg, 0, h); return; }
    g_par.h = h;
    g_par.step = step;
    g_par.job = job;
    g_par.arg = arg;
    SDL_SetAtomicInt(&g_par.next, 0);
    for (int i = 0; i < g_par.n; i++) SDL_SignalSemaphore(g_par.go);
    par_work();
    for (int i = 0; i < g_par.n; i++) SDL_WaitSemaphore(g_par.done);
}

void par_rows(int h, void (*job)(void *arg, int y0, int y1), void *arg) { par_run(h, PAR_BAND, job, arg); }
void par_tiles(int n, void (*job)(void *arg, int i0, int i1), void *arg) { par_run(n, 8, job, arg); }
