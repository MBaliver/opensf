#include "play.h"

/* ---- Audio helpers ---- */

static SDL_AudioSpec audio_spec_for_clip(const sf_voc_clip *c) {
    SDL_AudioSpec spec;
    spec.format = c->bits == 16 ? SDL_AUDIO_S16 : SDL_AUDIO_U8;
    spec.channels = (int)c->channels;
    spec.freq = (int)c->sample_rate;
    return spec;
}

/* A clip the original can play. RKC_DSOUND_VOC::Read (0x100014d0) makes a DirectSound buffer only for
 * wFormatTag 1 (and the buffer needs a format DirectSound accepts: 8 or 16 bits, mono or stereo);
 * any other clip keeps no buffer, and VOC::Play (0x10001dc0) calls GetStatus on that null buffer
 * first, which faults. The game never reaches a non-PCM clip (every shipped clip is PCM) and no play
 * path of the original gives one sound, so OpenSF keeps it silent. */
static int clip_playable(const sf_voc_clip *c) {
    return c->format_tag == 1 && (c->bits == 8 || c->bits == 16) &&
           (c->channels == 1 || c->channels == 2) && c->sample_rate > 0 && c->pcm && c->size > 0;
}

/* The music is one DirectSound buffer played with DSBPLAY_LOOPING (RKC_DSOUND_VOICE::Play
 * 0x10002060): the hardware wraps at the end of the buffer, whatever the game thread is doing. The
 * stream here is topped up with a whole clip from its own get-callback, in the audio thread, each
 * time less than one clip is queued; the main loop being stalled (a map load, a dragged window, a
 * debugger) therefore never lets it run dry. */
static void SDLCALL bgm_refill(void *ud, SDL_AudioStream *st, int additional, int total) {
    (void)additional;
    (void)total;
    const sf_audio *au = ud;
    if (au->bgm.count <= 0) return;
    const sf_voc_clip *c = &au->bgm.clips[0];
    if (SDL_GetAudioStreamQueued(st) < (int)c->size) SDL_PutAudioStreamData(st, c->pcm, (int)c->size);
}

/* Starts clip 0 of au->bgm from its beginning on a new looping stream at the music volume;
 * au->bgm_stream is NULL when the device or the clip cannot play. */
void audio_music_start(sf_audio *au) {
    au->bgm_stream = NULL;
    if (!au->dev || au->bgm.count <= 0 || !clip_playable(&au->bgm.clips[0])) return;
    const sf_voc_clip *c = &au->bgm.clips[0];
    SDL_AudioSpec spec = audio_spec_for_clip(c);
    SDL_AudioStream *st = SDL_CreateAudioStream(&spec, NULL);
    if (!st) return;
    SDL_SetAudioStreamGain(st, au->bgm_vol);
    SDL_PutAudioStreamData(st, c->pcm, (int)c->size);
    SDL_SetAudioStreamGetCallback(st, bgm_refill, au);
    SDL_BindAudioStream(au->dev, st);
    au->bgm_stream = st;
}

/* The game's music table lists BGM00..BGM10.Voc (the shipped game has
 * 00..06). Loading a track starts it from the beginning; the original does
 * that on every scenario load, even when the track stays the same. A
 * missing file leaves the music silent. */
enum { BGM_LAST = 10 };

void audio_load_bgm(sf_audio *au, const char *gamedir, int idx) {
    if (!au->dev || idx < 0 || idx > BGM_LAST) return;
    if (idx == au->bgm_index && au->bgm_stream && au->bgm.count > 0) {
        const sf_voc_clip *c = &au->bgm.clips[0];
        SDL_LockAudioStream(au->bgm_stream); /* the refill callback must not slip a clip in between */
        SDL_ClearAudioStream(au->bgm_stream);
        SDL_PutAudioStreamData(au->bgm_stream, c->pcm, (int)c->size);
        SDL_UnlockAudioStream(au->bgm_stream);
        return;
    }
    if (au->bgm_stream) {
        SDL_DestroyAudioStream(au->bgm_stream);
        au->bgm_stream = NULL;
    }
    sf_voc_free(&au->bgm);
    au->bgm_index = idx;

    char dir[1536], file[64], path[2048];
    snprintf(dir, sizeof dir, "%s/System/Game/Music", gamedir);
    snprintf(file, sizeof file, "BGM%02d.Voc", idx);
    if (!sf_path_ci(path, sizeof path, dir, file) || sf_voc_load(&au->bgm, path) != 0 || au->bgm.count <= 0)
        return;

    audio_music_start(au);
}

void audio_next_bgm(sf_audio *au, const char *gamedir) {
    int from = au->bgm_index < 0 ? 0 : au->bgm_index;
    for (int k = 1; k <= BGM_LAST + 1; k++) {
        audio_load_bgm(au, gamedir, (from + k) % (BGM_LAST + 1));
        if (au->bgm_stream) return;
    }
}

void audio_init(sf_audio *au, float bgm_vol, float sfx_vol) {
    memset(au, 0, sizeof *au);
    au->bgm_index = -1;
    au->bgm_vol = bgm_vol;
    au->sfx_vol = sfx_vol;
    au->sfx_log = getenv("OPENSF_SFX_LOG") != NULL;
}

/* The copies of each clip: the bank's header word plus one (5 for
 * Voice00.Voc), capped against a damaged file. */
enum { SFX_COPIES_MAX = 32 };

static void audio_alloc_voices(sf_audio *au) {
    au->sfx_copies = sf_sfx_copies(au->sfx.extra);
    if (au->sfx_copies > SFX_COPIES_MAX) au->sfx_copies = SFX_COPIES_MAX;
    if (au->sfx.count > 0)
        au->sfx_voice = calloc((size_t)au->sfx.count * (size_t)au->sfx_copies, sizeof *au->sfx_voice);
    if (!au->sfx_voice) au->sfx_copies = 0;
}

void audio_open(sf_audio *au, const char *gamedir, int bgm_idx) {
    au->dev = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, NULL);
    if (!au->dev) return;

    char dir[1536], path[2048];
    snprintf(dir, sizeof dir, "%s/System/Game/Voice", gamedir);
    if (sf_path_ci(path, sizeof path, dir, "Voice00.Voc") && sf_voc_load(&au->sfx, path) == 0)
        audio_alloc_voices(au);
    audio_load_bgm(au, gamedir, bgm_idx);
}

void audio_set_bgm_vol(sf_audio *au, float v) {
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    au->bgm_vol = v;
    if (au->bgm_stream) SDL_SetAudioStreamGain(au->bgm_stream, au->bgm_vol);
}

void audio_set_sfx_vol(sf_audio *au, float v) {
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    au->sfx_vol = v;
}

/* DirectSound (DSSCL_NORMAL, buffers without GLOBALFOCUS) silences every buffer while the game's
 * window is not the foreground one; the buffers keep playing and are heard again on return. The
 * output gain is 0 meanwhile, unless "Sound in Background" (g_opt.bg_sound) is on. */
void audio_set_focus(sf_audio *au, int focused) {
    au->unfocused = !focused;
    if (au->dev) SDL_SetAudioDeviceGain(au->dev, au->unfocused && !g_opt.bg_sound ? 0.0f : 1.0f);
}

/* The original ignores the window's close button (WM_CLOSE returns 0, 0x402b30): the game ends only
 * through the ESC window and the title's EXIT. SDL's own quit (a signal, the session ending) still
 * comes as SDL_EVENT_QUIT; a close request becomes one only with "Window Close Button Quits". */
static bool SDLCALL close_watch(void *ud, SDL_Event *ev) {
    (void)ud;
    if (ev->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && g_opt.close_btn) {
        SDL_Event q;
        SDL_zero(q);
        q.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&q);
    }
    return true;
}

void window_close_setup(void) {
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
    SDL_AddEventWatch(close_watch, NULL);
}

/* Per-frame audio upkeep: only the focus rule. The music loops by itself (bgm_refill). */
void audio_update_bgm(sf_audio *au) {
    audio_set_focus(au, !au->unfocused);
}

static int voice_busy(SDL_AudioStream *st) {
    return st && (SDL_GetAudioStreamQueued(st) > 0 || SDL_GetAudioStreamAvailable(st) > 0);
}

/* RKC_DSOUND's play: the first idle copy of the clip restarts from its
 * beginning at the effect volume, centred (no pan); with every copy busy
 * the play is dropped and nothing playing is cut off. The original plays
 * every effect at that one volume; `gain` (OpenSF's own per-sound mix)
 * counts only when the player turns g_opt.sfx_mix on. */
void audio_why(sf_audio *au, const char *why) {
    if (au && au->sfx_log) au->why = why;
}

long audio_log_tick; /* the replay's tick, for OPENSF_SOUND_LOG */

/* While another human's things run (game_turn) the listener is this machine's player, and a clip with no place of its own is
 * played where that human stands. */
static struct { int on; int32_t lx, ly, x, y; } g_ear;
void audio_ear(int on, int32_t lx, int32_t ly, int32_t x, int32_t y) {
    g_ear.on = on;
    g_ear.lx = lx; g_ear.ly = ly; g_ear.x = x; g_ear.y = y;
}

int audio_play_sfx(sf_audio *au, int id, float gain) {
    if (g_ear.on && !sf_sfx_audible(g_ear.lx, g_ear.ly, g_ear.x, g_ear.y, 0)) return -1;
    static FILE *log; /* OPENSF_SOUND_LOG=FILE: `tick clip` of every effect asked for (tools/difftest/sounds.py) */
    static int log_init;
    if (!log_init) { log_init = 1; const char *f = getenv("OPENSF_SOUND_LOG"); if (f) log = fopen(f, "w"); }
    if (log) { fprintf(log, "%ld %d\n", audio_log_tick, id); fflush(log); }
    const char *why = au->why ? au->why : "";
    au->why = NULL;
    if (!au->dev && au->sfx_log) { /* headless: still say what the game asked for */
        fprintf(stderr, "sfx 0x%02x (%d): requested  %s\n", id, id, why);
        return -1;
    }
    if (!au->dev || au->muted || id < 0 || id >= au->sfx.count ||
        !au->sfx_voice)
        return -1;
    const sf_voc_clip *c = &au->sfx.clips[id];
    if (!clip_playable(c)) return -1;

    int busy[SFX_COPIES_MAX];
    for (int i = 0; i < au->sfx_copies; i++)
        busy[i] = voice_busy(au->sfx_voice[i * au->sfx.count + id]);
    int k = sf_sfx_pick_copy(busy, au->sfx_copies);
    if (au->sfx_log) {
        if (k < 0) fprintf(stderr, "sfx 0x%02x (%d): dropped, all %d copies busy  %s\n", id, id, au->sfx_copies, why);
        else fprintf(stderr, "sfx 0x%02x (%d): copy %d of %d  %s\n", id, id, k, au->sfx_copies, why);
    }
    if (k < 0) return -1;

    SDL_AudioStream **slot = &au->sfx_voice[k * au->sfx.count + id];
    if (!*slot) {
        SDL_AudioSpec spec = audio_spec_for_clip(c);
        *slot = SDL_CreateAudioStream(&spec, NULL);
        if (!*slot) return -1;
        SDL_BindAudioStream(au->dev, *slot);
    }
    SDL_ClearAudioStream(*slot);
    SDL_SetAudioStreamGain(*slot, (g_opt.sfx_mix ? gain : 1.0f) * au->sfx_vol);
    SDL_PutAudioStreamData(*slot, c->pcm, (int)c->size);
    SDL_FlushAudioStream(*slot);
    return k * au->sfx.count + id; /* DSOUND::Play returns the voice index copy * count + clip */
}

int audio_play_sfx_at(sf_audio *au, int id, float gain, int32_t lx, int32_t ly,
                      int32_t x, int32_t y, int global) {
    const int ear = g_ear.on;
    if (ear) { lx = g_ear.lx; ly = g_ear.ly; }
    if (!sf_sfx_audible(lx, ly, x, y, global)) {
        if (au->sfx_log)
            fprintf(stderr, "sfx 0x%02x (%d): dropped, %.0f units away  %s\n", id, id,
                    sqrt((double)sf_sfx_dist2(lx, ly, x, y)), au->why ? au->why : "");
        au->why = NULL;
        return -1;
    }
    g_ear.on = 0; /* the place has been looked at */
    int r = audio_play_sfx(au, id, gain);
    g_ear.on = ear;
    return r;
}

static void audio_stop_sfx(sf_audio *au) {
    for (int i = 0; au->sfx_voice && i < au->sfx.count * au->sfx_copies; i++)
        if (au->sfx_voice[i]) SDL_ClearAudioStream(au->sfx_voice[i]);
}

void audio_toggle_mute(sf_audio *au) {
    au->muted ^= 1;
    if (!au->dev) return;
    if (au->muted) {
        SDL_PauseAudioDevice(au->dev);
        audio_stop_sfx(au);
    } else {
        SDL_ResumeAudioDevice(au->dev);
    }
}

void audio_free(sf_audio *au) {
    for (int i = 0; au->sfx_voice && i < au->sfx.count * au->sfx_copies; i++)
        if (au->sfx_voice[i]) SDL_DestroyAudioStream(au->sfx_voice[i]);
    free(au->sfx_voice);
    if (au->bgm_stream) SDL_DestroyAudioStream(au->bgm_stream);
    if (au->dev) SDL_CloseAudioDevice(au->dev);
    sf_voc_free(&au->bgm);
    sf_voc_free(&au->sfx);
    memset(au, 0, sizeof *au);
}

/* ---- sfplay --audio-test ---- */

static int st_fail;

static void st_check(const char *what, long got, long want) {
    printf("%s %s: got %ld, want %ld\n", got == want ? "PASS" : "FAIL", what, got, want);
    if (got != want) st_fail++;
}

int audio_selftest(const char *gamedir) {
    if (!SDL_Init(SDL_INIT_AUDIO)) {
        printf("FAIL SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    const char *drv = SDL_GetCurrentAudioDriver();
    if (!drv || strcmp(drv, "dummy") != 0) { /* never make noise on a real device */
        printf("refused: run with SDL_AUDIO_DRIVER=dummy (driver is %s)\n", drv ? drv : "none");
        SDL_Quit();
        return 2;
    }
    st_fail = 0;

    /* The core rules, without a device. */
    st_check("audible at 3000 units", sf_sfx_audible(0, 0, 3000, 0, 0), 1);
    st_check("audible at 3000.86 units (truncated to 3000)", sf_sfx_audible(0, 0, 2122, 2122, 0), 1);
    st_check("audible at 3001 units", sf_sfx_audible(0, 0, 3001, 0, 0), 0);
    st_check("audible at 3001.67 units", sf_sfx_audible(0, 0, 2122, 2123, 0), 0);
    st_check("audible far away when global", sf_sfx_audible(0, 0, 100000, -100000, 1), 1);
    int busy[5] = { 1, 1, 0, 1, 0 };
    st_check("first idle copy", sf_sfx_pick_copy(busy, 5), 2);
    for (int i = 0; i < 5; i++) busy[i] = 1;
    st_check("no idle copy", sf_sfx_pick_copy(busy, 5), -1);

    sf_audio au;
    audio_init(&au, 0.5f, 1.0f);
    audio_open(&au, gamedir, 0);
    if (!au.dev || au.sfx.count <= 0x17) {
        printf("FAIL no device or no Voice00.Voc\n");
        audio_free(&au);
        SDL_Quit();
        return 1;
    }
    au.sfx_log = 1;
    printf("Voice00.Voc: %d clips, header word %d\n", au.sfx.count, (int)au.sfx.extra);
    st_check("copies per clip", au.sfx_copies, 5);

    /* Polyphony: seven hits at once. */
    const int n = au.sfx.count;
    const int want[7] = { 0x13, n + 0x13, 2 * n + 0x13, 3 * n + 0x13, 4 * n + 0x13, -1, -1 };
    for (int i = 0; i < 7; i++) {
        char what[64];
        snprintf(what, sizeof what, "hit 0x13 play %d", i + 1);
        st_check(what, audio_play_sfx(&au, 0x13, 1.0f), want[i]);
    }
    st_check("another clip has its own copies (0x17)", audio_play_sfx(&au, 0x17, 1.0f), 0x17);

    /* Range, with the listener at (1000, 1000). */
    st_check("0x16 at 3000 units", audio_play_sfx_at(&au, 0x16, 1.0f, 1000, 1000, 4000, 1000, 0), 0x16);
    st_check("0x16 at 3001 units", audio_play_sfx_at(&au, 0x16, 1.0f, 1000, 1000, 4001, 1000, 0), -1);
    st_check("0x16 at 3001.67 units", audio_play_sfx_at(&au, 0x16, 1.0f, 1000, 1000, 3122, 3123, 0), -1);
    st_check("0x16 global at 9000 units", audio_play_sfx_at(&au, 0x16, 1.0f, 1000, 1000, 10000, 1000, 1), n + 0x16);

    /* The copies come free once the clip has played out. */
    const sf_voc_clip *c = &au.sfx.clips[0x13];
    uint32_t bps = c->sample_rate * c->channels * (c->bits / 8u);
    uint32_t ms = bps ? (uint32_t)((uint64_t)c->size * 1000u / bps) : 0;
    printf("clip 0x13 lasts %u ms; waiting %u ms\n", ms, ms + 600);
    SDL_Delay(ms + 600);
    st_check("hit 0x13 after it played out", audio_play_sfx(&au, 0x13, 1.0f), 0x13);

    /* Music: which tracks exist, restart, missing tracks, F11. */
    char dir[1536], file[64], path[2048];
    snprintf(dir, sizeof dir, "%s/System/Game/Music", gamedir);
    int last = -1;
    for (int i = 0; i <= BGM_LAST; i++) {
        snprintf(file, sizeof file, "BGM%02d.Voc", i);
        int have = sf_path_ci(path, sizeof path, dir, file);
        printf("BGM%02d.Voc: %s\n", i, have ? "present" : "absent");
        if (have) last = i;
    }
    audio_load_bgm(&au, gamedir, last);
    SDL_AudioStream *was = au.bgm_stream;
    audio_load_bgm(&au, gamedir, last);
    st_check("same track again restarts the same stream", au.bgm_stream == was && was != NULL, 1);
    if (last < BGM_LAST) {
        audio_load_bgm(&au, gamedir, last + 1);
        st_check("a missing track is silent", au.bgm_stream == NULL, 1);
        audio_load_bgm(&au, gamedir, last);
        audio_next_bgm(&au, gamedir);
        st_check("F11 past the last track wraps to BGM00", au.bgm_index, 0);
    }

    /* The fight's clips (ShadowFlare.exe tables, see docs/formats.md). */
    st_check("Warrior grunt 1, man", sf_sfx_blow_grunt(1, 0), 0x60);
    st_check("Warrior grunt 3, man", sf_sfx_blow_grunt(1, 2), 0x62);
    st_check("Warrior grunt 2, woman", sf_sfx_blow_grunt(0, 1), 0x64);
    st_check("sword of weight 59 swings 1", sf_sfx_weapon_swing(1, 59), 1);
    st_check("axe of weight 60 swings 2", sf_sfx_weapon_swing(1, 60), 2);
    st_check("goblin (2) death cry", sf_sfx_enemy_death(2), 104);
    st_check("char 3 anim 7 bit 0", sf_sfx_enemy_cell(3, 7, 0), 91);
    st_check("char 4 anim 5 bit 1", sf_sfx_enemy_cell(4, 5, 1), 89);
    st_check("goblin attack cell: silent", sf_sfx_enemy_cell(2, 4, 0), -1);
    st_check("any dying animation falls back to 86", sf_sfx_enemy_cell(2, 3, 0), 86);

    /* RKC_DSOUND_VOC::Read (0x100014d0): the V001 / V002 layouts and aliases. */
    {
        uint8_t b[2048];
        size_t n = 0;
        memset(b, 0, sizeof b);
        memcpy(b, "VoiceData  V002", 15); n = 16;
        b[n] = 2; n += 4;                          /* count (no extra word below V003) */
        for (int k = 0; k < 2; k++) {              /* clip 0 real, clip 1 an alias of it */
            b[n] = (uint8_t)(k ? 1 : 0); n += 4;   /* flags */
            memcpy(b + n, k ? "SND" : "snd", 4); n += 256;
            if (k) continue;
            n += 256;                              /* second name, dropped */
            b[n] = 1; b[n + 2] = 1; b[n + 4] = 0x44; b[n + 5] = 0xAC; b[n + 14] = 8; n += 18;
            b[n] = 3; n += 4;
            b[n] = 7; b[n + 1] = 8; b[n + 2] = 9; n += 3;
        }
        sf_voc v;
        int rc = sf_voc_parse(&v, b, (long)n);
        st_check("V002 with an alias parses", rc == (int)n, 1);
        st_check("an alias takes its source's size", v.count == 2 && v.clips[1].size == 3, 1);
        st_check("an alias takes its source's samples", v.count == 2 && v.clips[1].pcm && v.clips[1].pcm[2] == 9, 1);
        st_check("V002 has no extra word", v.extra, 0);
        sf_voc_free(&v);
        b[16 + 4 + 4 + 256 * 0] = 0;               /* alias flag stays; break the source name */
        memcpy(b + 24, "x", 2);
        st_check("an alias without a source fails the load", sf_voc_parse(&v, b, (long)n) < 0, 1);
        sf_voc_free(&v);
        memcpy(b, "VoiceData  V001", 15);
        st_check("V001 with count 2 and a short body fails", sf_voc_parse(&v, b, 40) < 0, 1);
        sf_voc_free(&v);
    }

    audio_free(&au);
    SDL_Quit();
    printf("%s: %d failure(s)\n", st_fail ? "FAILED" : "ALL PASS", st_fail);
    return st_fail ? 1 : 0;
}
