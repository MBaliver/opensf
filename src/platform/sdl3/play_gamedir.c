/* Started with no arguments (a double click): where the settings are kept and where the game is. */
#include "play_gamedir.h"
#include "fs.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#else
#include <unistd.h>
#endif

static const char *const GAMEDIR_FILE = "opensf-game.cfg"; /* one line: the game folder */

/* NULL = playable, else what to tell the player */
static const char *gamedir_fault(const char *dir) {
    char sub[1200], path[1400];
    snprintf(sub, sizeof sub, "%s/System/Common/Pattern", dir);
    if (!sf_path_ci(path, sizeof path, sub, "Font01.njp"))
        return "This is not the ShadowFlare folder. Choose the one that has ShadowFlare.exe in it.";
    snprintf(sub, sizeof sub, "%s/Save", dir);
    SDL_CreateDirectory(sub); /* it may be there already */
    snprintf(path, sizeof path, "%s/opensf-write.tmp", sub);
    FILE *f = fopen(path, "wb");
    if (!f)
        return "OpenSF cannot write in this folder, so your characters would not be saved. "
               "Copy the ShadowFlare folder to a place of your own (Documents, for example) and choose the copy.";
    fclose(f);
    remove(path);
    return NULL;
}

typedef struct { char *out; size_t n; SDL_AtomicInt done; } pick; /* done: 1 = chosen, 2 = cancelled, 3 = no dialog */

static void SDLCALL picked(void *user, const char *const *files, int filter) {
    pick *p = user;
    (void)filter;
    if (files && files[0]) snprintf(p->out, p->n, "%s", files[0]);
    SDL_SetAtomicInt(&p->done, !files ? 3 : files[0] ? 1 : 2);
}

int gamedir_app_start(char *out, size_t n) {
    char *pref = SDL_GetPrefPath(NULL, "OpenSF");
    if (!pref || chdir(pref) != 0) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenSF", "OpenSF cannot open its settings folder.", NULL);
        SDL_free(pref);
        return -1;
    }
    SDL_free(pref);

    const char *base = SDL_GetBasePath(); /* put next to ShadowFlare.exe: that is the game */
    if (base) {
        snprintf(out, n, "%s", base);
        size_t l = strlen(out);
        if (l > 1 && (out[l - 1] == '/' || out[l - 1] == '\\')) out[l - 1] = '\0';
        if (!gamedir_fault(out)) return 0;
    }
    FILE *f = fopen(GAMEDIR_FILE, "r");
    if (f) {
        int got = fgets(out, (int)n, f) != NULL;
        fclose(f);
        out[strcspn(out, "\r\n")] = '\0';
        if (got && !gamedir_fault(out)) return 0;
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "%s\n", SDL_GetError()); return -1; }
    const char *say = "OpenSF needs your copy of ShadowFlare. Choose the folder that has ShadowFlare.exe in it.";
    for (;;) {
        const SDL_MessageBoxButtonData b[] = {
            { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Choose folder" }, /* first: Linux gives that one the focus */
            { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Quit" },
        };
        const SDL_MessageBoxData box = { SDL_MESSAGEBOX_INFORMATION, NULL, "OpenSF", say, 2, b, NULL };
        int hit = 0;
        if (!SDL_ShowMessageBox(&box, &hit) || hit != 1) return -1;
        pick p = { .out = out, .n = n };
        SDL_ShowOpenFolderDialog(picked, &p, NULL, NULL, false);
        while (!SDL_GetAtomicInt(&p.done)) { SDL_PumpEvents(); SDL_Delay(10); }
        int r = SDL_GetAtomicInt(&p.done);
        if (r == 2) return -1;
        say = r == 3 ? "This system has no folder dialog. Start OpenSF from a terminal with: --title GAMEFOLDER" : gamedir_fault(out);
        if (!say) break;
    }
    f = fopen(GAMEDIR_FILE, "w");
    if (f) { fprintf(f, "%s\n", out); fclose(f); }
    return 0;
}
