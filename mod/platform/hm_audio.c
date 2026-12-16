/* Overwatch sound playback for the Hanzo/Mercy mod.
   Plays .ogg files converted from the user's own Overwatch install into
   mod-runtime/sounds/<event>/<n>.ogg (see tools/collect_hero_sounds.py). */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#endif
#include "hm_stb_vorbis.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define HM_VOICES 12
#define HM_EVENTS 96
#define HM_VARIANTS 64
struct hm_variant { short *pcm; int frames, channels, rate; };
struct hm_event { char name[48]; int count, tried, last; struct hm_variant v[HM_VARIANTS]; };
static struct hm_event events[HM_EVENTS];
static int event_count, audio_state = -1, next_voice;
static SDL_AudioDeviceID device;
static SDL_AudioStream *voices[HM_VOICES];
static SDL_AudioStream *loops[8];
static char loop_names[8][48];

static SDL_AudioDeviceID open_any(void){
    SDL_AudioDeviceID d = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, NULL), *ids;
    int n = 0, i;
    if(d) return d;
    fprintf(stderr, "[HM_AUDIO] default output failed: %s\n", SDL_GetError());
    ids = SDL_GetAudioPlaybackDevices(&n);
    for(i = 0; ids && i < n && !d; i++) d = SDL_OpenAudioDevice(ids[i], NULL);
    SDL_free(ids);
    return d;
}
/* Same fallback as the game's own sound (dsound_sdl.c): default output, then any other output,
   and if nothing opens, try again every 2 s instead of staying silent for the session. */
static int audio_ready(void){
    static Uint64 last_try; int i;
    if(audio_state > 0) return 1;
    if(audio_state == 0 && SDL_GetTicks() - last_try < 2000) return 0;
    last_try = SDL_GetTicks(); audio_state = 0;
    if(!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)){
        fprintf(stderr, "[HM_AUDIO] audio init failed: %s\n", SDL_GetError()); return 0;
    }
    device = open_any();
    if(!device){ fprintf(stderr, "[HM_AUDIO] no playback device: %s (retrying)\n", SDL_GetError()); return 0; }
    for(i = 0; i < HM_VOICES; i++){
        voices[i] = SDL_CreateAudioStream(NULL, NULL);
        if(!voices[i] || !SDL_BindAudioStream(device, voices[i])){ fprintf(stderr, "[HM_AUDIO] stream failed: %s\n", SDL_GetError()); return 0; }
    }
    audio_state = 1;
    {   /* which output the Overwatch sounds go to */
        const char *dn = SDL_GetAudioDeviceName(device);
        fprintf(stderr, "[HM_AUDIO] ready driver=%s device=%s\n", SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?", dn ? dn : "?");
    }
    return 1;
}

static struct hm_event *find_event(const char *name){
    const char *root = getenv("HALO_DATA_ROOT");
    char path[1024]; int i;
    for(i = 0; i < event_count; i++) if(!strcmp(events[i].name, name)) return &events[i];
    if(event_count >= HM_EVENTS) return NULL;
    {
        struct hm_event *e = &events[event_count++];
        snprintf(e->name, sizeof(e->name), "%s", name);
        for(i = 0; i < HM_VARIANTS; i++){
            struct hm_variant *v = &e->v[e->count];
            snprintf(path, sizeof(path), "%s/sounds/%s/%d.ogg", root ? root : ".", name, i);
            v->frames = stb_vorbis_decode_filename(path, &v->channels, &v->rate, &v->pcm);
            if(v->frames <= 0 || !v->pcm){ v->frames = 0; break; }
            e->count++;
        }
        fprintf(stderr, "[HM_AUDIO] %s: %d variants\n", name, e->count);
        return e;
    }
}

static void queue(SDL_AudioStream *s, struct hm_variant *v, float gain){
    SDL_AudioSpec spec;
    spec.format = SDL_AUDIO_S16; spec.channels = v->channels; spec.freq = v->rate;
    SDL_ClearAudioStream(s);
    SDL_SetAudioStreamFormat(s, &spec, NULL);
    SDL_SetAudioStreamGain(s, gain);
    SDL_PutAudioStreamData(s, v->pcm, v->frames * v->channels * (int)sizeof(short));
}

/* One-shot: picks a random variant, like Overwatch's randomized sound banks. */
void hm_sound(const char *name, float gain){
    struct hm_event *e; int i, pick = -1;
    if(!audio_ready() || !(e = find_event(name)) || !e->count) return;
    for(i = 0; i < HM_VOICES; i++) if(SDL_GetAudioStreamQueued(voices[i]) == 0){ pick = i; break; }
    if(pick < 0){ pick = next_voice; next_voice = (next_voice + 1) % HM_VOICES; }
    queue(voices[pick], &e->v[rand() % e->count], gain);
}

/* Looping sound in a named slot (e.g. Mercy's beams). gain 0 stops it. */
void hm_sound_loop(int slot, const char *name, float gain){
    struct hm_event *e;
    if(slot < 0 || slot >= 8 || !audio_ready()) return;
    if(!loops[slot]){ loops[slot] = SDL_CreateAudioStream(NULL, NULL); if(!loops[slot] || !SDL_BindAudioStream(device, loops[slot])) return; }
    if(gain <= 0 || !name){ SDL_ClearAudioStream(loops[slot]); loop_names[slot][0] = 0; return; }
    if(!(e = find_event(name)) || !e->count) return;
    if(strcmp(loop_names[slot], name)){ snprintf(loop_names[slot], sizeof(loop_names[slot]), "%s", name); queue(loops[slot], &e->v[0], gain); }
    else if(SDL_GetAudioStreamQueued(loops[slot]) < e->v[0].rate / 4 * e->v[0].channels * 2){
        SDL_SetAudioStreamGain(loops[slot], gain);
        SDL_PutAudioStreamData(loops[slot], e->v[0].pcm, e->v[0].frames * e->v[0].channels * (int)sizeof(short));
    }
}

/* Decode an event's files ahead of time (at map start), so the first kill line or ability sound
   doesn't stall a frame while its .ogg files are decoded. */
void hm_sound_preload(const char *name){ find_event(name); }

/* Voice lines: one channel per hero (0 Hanzo, 1 Mercy), so a hero never talks over themself, like
   Overwatch's voice priority. A line that isn't urgent is dropped while the hero is still speaking;
   an urgent one (ultimate, Resurrect) cuts in. Never the same line twice in a row. Returns 1 if spoken. */
int hm_voice(int who, const char *name, float gain, int interrupt){
    static SDL_AudioStream *vs[2]; struct hm_event *e; int k;
    if(who < 0 || who > 1 || !audio_ready()) return 0;
    if(!vs[who]){ vs[who] = SDL_CreateAudioStream(NULL, NULL); if(!vs[who] || !SDL_BindAudioStream(device, vs[who])){ vs[who] = NULL; return 0; } }
    if(!interrupt && SDL_GetAudioStreamQueued(vs[who]) > 0) return 0;
    if(!(e = find_event(name)) || !e->count) return 0;
    k = rand() % e->count; if(e->count > 1 && k == e->last) k = (k + 1) % e->count; e->last = k;
    queue(vs[who], &e->v[k], gain);
    return 1;
}
