// platform parts taken over from ctr-native + our shell
#include "pre.h"
#include <common.h>
#include <psx/libetc.h>
#undef RECT
#include "platform/native_disc_image.c"
#include "platform/native_assets.c"
#define NativeAudio_SpuInit orig_SpuInit
#define NativeAudio_StopXA orig_StopXA
#define NativeAudio_PlayXATrack orig_PlayXATrack
#define NativeAudio_PlayXAFile orig_PlayXAFile
#define NativeAudio_GetXAMaxSample orig_GetXAMaxSample
#define NativeAudio_GetXAMaxSampleAtOffset orig_GetXAMaxSampleAtOffset
#include "platform/native_audio.c"
#undef NativeAudio_SpuInit
#undef NativeAudio_StopXA
#undef NativeAudio_PlayXATrack
#undef NativeAudio_PlayXAFile
#undef NativeAudio_GetXAMaxSample
#undef NativeAudio_GetXAMaxSampleAtOffset
#include "snd.c"
#include "platform/native_memory.c"
#include "platform/native_cd.c"
#include "platform/native_gpu_links.c"
#define GetRCnt orig_GetRCnt
#include "platform/native_libapi.c"
#undef GetRCnt
#include "platform/native_libetc.c"
#include "platform/native_libpad.c"
#include "platform/native_libspu.c"
#include "platform/native_memcard.c"
#include "platform/native_memcard_adapter.c"
#include "platform/native_str.c"
#include "shell.c"
