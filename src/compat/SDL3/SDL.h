// The few SDL names native_audio.c and friends use; the port has its own sound output.
#ifndef SDL_h_
#define SDL_h_
#define SDLCALL
typedef unsigned SDL_AudioDeviceID; typedef struct SDL_AudioStream SDL_AudioStream;
typedef struct { int format, channels, freq; } SDL_AudioSpec;
void snd_lock(void); void snd_unlock(void);                                // plat side: one lock between the game and the sound thread
#define SDL_LockAudioStream(s) snd_lock()
#define SDL_UnlockAudioStream(s) snd_unlock()
#define SDL_ClearAudioStream(s) ((void)0)
#define SDL_HINT_AUDIO_DRIVER "a"
#define SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES "b"
#define SDL_GetHint(a) "x"
#define SDL_SetHint(a,b) ((void)0)
#define SDL_GetAudioStreamQueued(s) 0
#define SDL_PutAudioStreamData(s,p,n) 1
#define SDL_INIT_AUDIO 0
#define SDL_InitSubSystem(x) 0
#define SDL_QuitSubSystem(x) ((void)0)
#define SDL_AUDIO_S16 0
#define SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK 0
#define SDL_OpenAudioDeviceStream(a,b,c,d) ((void)(c),(SDL_AudioStream*)0)
#define SDL_GetError() ""
#define SDL_GetAudioStreamDevice(s) 0
#define SDL_GetAudioDeviceFormat(a,b,c) 0
#define SDL_GetAudioStreamFormat(a,b,c) 0
#define SDL_DestroyAudioStream(s) ((void)0)
#define SDL_ResumeAudioStreamDevice(s) 1
#define SDL_GetCurrentAudioDriver() ""
#endif
