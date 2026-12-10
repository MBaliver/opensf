#include "play.h"

/* ---- Audio helpers ---- */

static SDL_AudioSpec audio_spec_for_clip(const sf_voc_clip *c) {
    SDL_AudioSpec spec;
    spec.format = c->bits == 16 ? SDL_AUDIO_S16 : SDL_AUDIO_U8;
    spec.channels = (int)c->channels;
    spec.freq = (int)c->sample_rate;
    return spec;
}

void audio_load_bgm(sf_audio *au, const char *gamedir, int idx) {
    if (!au->dev || idx < 0 || idx > 6) return;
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

    const sf_voc_clip *c = &au->bgm.clips[0];
    SDL_AudioSpec spec = audio_spec_for_clip(c);
    au->bgm_stream = SDL_CreateAudioStream(&spec, NULL);
    if (!au->bgm_stream) return;
    SDL_SetAudioStreamGain(au->bgm_stream, au->bgm_vol);
    SDL_BindAudioStream(au->dev, au->bgm_stream);
    SDL_PutAudioStreamData(au->bgm_stream, c->pcm, (int)c->size);
}

void audio_init(sf_audio *au, float bgm_vol, float sfx_vol) {
    memset(au, 0, sizeof *au);
    au->bgm_vol = bgm_vol;
    au->sfx_vol = sfx_vol;
}

void audio_open(sf_audio *au, const char *gamedir, int bgm_idx) {
    au->dev = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, NULL);
    if (!au->dev) return;

    char dir[1536], path[2048];
    snprintf(dir, sizeof dir, "%s/System/Game/Voice", gamedir);
    if (sf_path_ci(path, sizeof path, dir, "Voice00.Voc"))
        sf_voc_load(&au->sfx, path);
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

void audio_update_bgm(sf_audio *au) {
    if (!au->dev || au->muted || !au->bgm_stream || au->bgm.count <= 0) return;
    const sf_voc_clip *c = &au->bgm.clips[0];
    if (SDL_GetAudioStreamQueued(au->bgm_stream) < (int)(c->size / 2))
        SDL_PutAudioStreamData(au->bgm_stream, c->pcm, (int)c->size);
}

void audio_play_sfx(sf_audio *au, int id, float gain) {
    if (!au->dev || au->muted || au->sfx_vol <= 0.001f || id < 0 || id >= au->sfx.count) return;
    const sf_voc_clip *c = &au->sfx.clips[id];
    if (!c->pcm || c->size == 0) return;

    int s = au->sfx_next;
    au->sfx_next = (au->sfx_next + 1) & 7;
    if (au->sfx_streams[s]) {
        SDL_DestroyAudioStream(au->sfx_streams[s]);
        au->sfx_streams[s] = NULL;
    }
    SDL_AudioSpec spec = audio_spec_for_clip(c);
    SDL_AudioStream *st = SDL_CreateAudioStream(&spec, NULL);
    if (!st) return;
    SDL_SetAudioStreamGain(st, gain * au->sfx_vol);
    SDL_BindAudioStream(au->dev, st);
    SDL_PutAudioStreamData(st, c->pcm, (int)c->size);
    SDL_FlushAudioStream(st);
    au->sfx_streams[s] = st;
}

void audio_toggle_mute(sf_audio *au) {
    au->muted ^= 1;
    if (!au->dev) return;
    if (au->muted) SDL_PauseAudioDevice(au->dev);
    else SDL_ResumeAudioDevice(au->dev);
}

void audio_free(sf_audio *au) {
    for (int i = 0; i < 8; i++)
        if (au->sfx_streams[i]) SDL_DestroyAudioStream(au->sfx_streams[i]);
    if (au->bgm_stream) SDL_DestroyAudioStream(au->bgm_stream);
    if (au->dev) SDL_CloseAudioDevice(au->dev);
    sf_voc_free(&au->bgm);
    sf_voc_free(&au->sfx);
    memset(au, 0, sizeof *au);
}

