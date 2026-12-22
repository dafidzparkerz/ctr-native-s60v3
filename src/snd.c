// Sound for the phone: the SPU's 24 voices, its reverb and the disc's XA streams, mixed in blocks at 22050 Hz (half the SPU's clock).
// Uses the state and the register functions of native_audio.c; only the mixing and the XA reading are ours.
// snd_render runs in the sound thread, everything else in the game's. The XA file is opened and read by the sound thread alone.
#include "plat_api.h"
#define BLK 32                                          // output frames per block = 64 SPU ticks
#define TICKS (BLK * 2)

#ifdef CTR_PHONE
#include "sys_api.h"
#define xf_open(p) p_open(p, 0)
#define xf_read(h, pos, b, n) p_read(h, pos, b, n)
#define xf_close(h) p_close(h)
#else
#include <fcntl.h>
#include <unistd.h>
#define xf_open(p) open(p, O_RDONLY)
#define xf_read(h, pos, b, n) ((int)pread(h, b, n, pos))
#define xf_close(h) close(h)
#endif

static void gaussInit(void);
s32 NativeAudio_SpuInit(void) {
	if (s_audio.init) return 1;
	memset(&s_audio.spu, 0, sizeof s_audio.spu); memset(s_audio.voices, 0, sizeof s_audio.voices); memset(&s_audio.reverb, 0, sizeof s_audio.reverb);
	s_audio.cdMixEnabled = 1; s_audio.masterVolumeLeft = s_audio.masterVolumeRight = 0x3fff; s_audio.commonAttr.mvol.left = s_audio.commonAttr.mvol.right = 0x3fff;
	s_audio.commonAttr.cd.mix = 1; s_audio.reverbAttr.mode = SPU_REV_MODE_OFF;
	s_audio.output.stream = (SDL_AudioStream *)1;       // from now on the lock works
	gaussInit(); s_audio.init = 1; return 1; }

/* ---- XA: every channel has one sector in 8 (music, stereo) or 16 (speech, mono), the first at its own number ---- */
#define XR 8192
static struct { char path[300]; int gen, ch, stride, count, stereo; } xq;          // asked for by the game (under the lock)
static struct { int gen, file, next; unsigned dec; struct NativeAudioXaDecodeState st; } xs = { 0, -1 };
static unsigned xpos, xfrac;                            // place in the decoded sound, 37800 Hz
static s16 xring[XR][2];
static u8 xsec[XA_FULL_SECTOR_SIZE];

static void xaUnit(const u8 *f, int unit, int *po, int *pp, s16 *out, int step) {
	int prm = f[4 + ((unit & 3) | (unit & 4) << 1)], sh = prm & 15, w = prm >> 4, o = *po, p = *pp, i; const u8 *d = f + 16 + (unit >> 1);
	if (w > 4) w = 4; int w0 = s_posTable[w], w1 = s_negTable[w], up = unit & 1 ? 0 : 4;
	for (i = 0; i < 28; i++, d += 4, out += step) { int s = (((s16)((d[0] << up & 0xf0) << 8)) >> sh) + ((o * w0 + p * w1 + 32) >> 6); s = NativeAudio_Clamp16(s); p = o; o = s; *out = s; }
	*po = o; *pp = p; }
static void xaSector(void) { int fr, u, k; s16 t[28];
	for (fr = 0; fr < 18; fr++) { const u8 *f = xsec + 24 + fr * 128;
		if (xq.stereo) for (u = 0; u < 8; u += 2) { s16 *o = xring[(xs.dec) & (XR - 1)];
			// 2016 frames a sector do not divide the ring: go through a small buffer at its end
			if ((xs.dec & (XR - 1)) <= XR - 28) { xaUnit(f, u, &xs.st.old[0], &xs.st.older[0], o, 2); xaUnit(f, u + 1, &xs.st.old[1], &xs.st.older[1], o + 1, 2); }
			else for (k = 0; k < 2; k++) { int i; xaUnit(f, u + k, &xs.st.old[k], &xs.st.older[k], t, 1); for (i = 0; i < 28; i++) xring[(xs.dec + i) & (XR - 1)][k] = t[i]; }
			xs.dec += 28; }
		else for (u = 0; u < 8; u++) { int i; xaUnit(f, u, &xs.st.old[0], &xs.st.older[0], t, 1); for (i = 0; i < 28; i++, xs.dec++) xring[xs.dec & (XR - 1)][0] = xring[xs.dec & (XR - 1)][1] = t[i]; } } }
// called without the lock: reading may take a while
static void xaFill(void) { char path[300]; int gen, active, ch, stride, count, ok;
	for (;;) { NativeAudio_LockOutput(); gen = xq.gen; active = s_audio.xa.active; ch = xq.ch; stride = xq.stride; count = xq.count; if (gen != xs.gen) strcpy(path, xq.path); NativeAudio_UnlockOutput();
		if (gen != xs.gen) { if (xs.file >= 0) xf_close(xs.file); xs.file = -1; xs.gen = gen; xs.next = 0; xs.dec = 0; memset(&xs.st, 0, sizeof xs.st); if (active) xs.file = xf_open(path);
			if (active && xs.file < 0) { NativeAudio_LockOutput(); if (gen == xq.gen) s_audio.xa.active = 0; NativeAudio_UnlockOutput(); } }
		if (!active || xs.file < 0 || xs.next >= count || xs.dec - xpos > 3000) return;
		ok = xf_read(xs.file, (ch + xs.next * stride) * XA_FULL_SECTOR_SIZE, xsec, sizeof xsec) == sizeof xsec && (xsec[18] & 4) && xsec[17] == ch;
		NativeAudio_LockOutput(); if (gen == xq.gen) { if (!ok) { memset(xsec + 24, 0, 18 * 128); } xaSector(); } NativeAudio_UnlockOutput(); xs.next++; } }
static void xaStopNoLock(void) { s_audio.xa.active = 0; xq.gen++; xpos = xfrac = 0; }
void NativeAudio_StopXA(void) { NativeAudio_LockOutput(); xaStopNoLock(); s_audio.xa.hasTrackIdentity = 0; NativeAudio_UnlockOutput(); }
int NativeAudio_PlayXATrack(int cat, int id, int vl, int vr) { struct NativeAudioXaTrackInfo inf; char p[128], full[300]; int n;
	if (!NativeAudio_SpuInit() || !NativeAudio_LookupXATrackInfo(cat, id, &inf) || !NativeAudio_BuildXAPath(p, sizeof p, cat, inf.fileNumber) || !NativeAssets_ResolvePath(p, full, sizeof full)) return 0;
	NativeAudio_LockOutput(); xaStopNoLock(); strcpy(xq.path, full); xq.stereo = cat == 0; xq.stride = cat == 0 ? 8 : 16; xq.ch = inf.channelFilter; n = (inf.numSectors - inf.channelFilter + xq.stride - 1) / xq.stride; xq.count = n > 0 ? n : 0;
	s_audio.xa.frameCount = xq.count * (xq.stereo ? XA_SECTOR_MAX_SAMPLES / 2 : XA_SECTOR_MAX_SAMPLES); s_audio.xa.sampleRate = XA_SAMPLE_RATE_37800; s_audio.xa.categoryID = cat; s_audio.xa.xaID = id; s_audio.xa.hasTrackIdentity = 1;
	s_audio.xa.positionFp = 0; s_audio.xa.outputFrame = 0; s_audio.xa.volumeLeft = vl; s_audio.xa.volumeRight = vr; s_audio.commonAttr.cd.volume.left = vl; s_audio.commonAttr.cd.volume.right = vr; s_audio.xa.active = xq.count > 0;
	NativeAudio_UnlockOutput(); return xq.count > 0; }
int NativeAudio_PlayXAFile(const char *p, int ch, int vl, int vr) { (void)p; (void)ch; (void)vl; (void)vr; return 0; }       // scrapbook film: not in the port
static int xaMax(unsigned f) { int i, m = 0; if (s_audio.xa.active && xs.gen == xq.gen) for (i = 0; i < 128; i++, f++) if (f < xs.dec && xs.dec - f <= XR) { int a = xring[f & (XR - 1)][0], b = xring[f & (XR - 1)][1]; if (a < 0) a = -a; if (b < 0) b = -b; if (a > m) m = a; if (b > m) m = b; } return m; }
int NativeAudio_GetXAMaxSample(void) { NativeAudio_LockOutput(); int m = xaMax(xpos); NativeAudio_UnlockOutput(); return m; }
int NativeAudio_GetXAMaxSampleAtOffset(int o) { if (o < 0) return 0; NativeAudio_LockOutput(); int m = xaMax((unsigned)o * 256u / 7 * 6); NativeAudio_UnlockOutput(); return m; }

/* ---- mixing ---- */
static int mixb[BLK][2], revb[BLK][2];                  // 1 = 1/32 of an output step
static int vol15(int v) { return v < 0 ? 0 : v; }
#define XSTEP 112347                                    // 37800 / 22050
static void xaMix(void) { int i, gl, gr; unsigned p = xpos, f = xfrac; int (*m)[2] = mixb, (*r)[2] = revb;
	if (!s_audio.xa.active) return;
	if (p >= (unsigned)s_audio.xa.frameCount) { s_audio.xa.active = 0; return; }
	if (xs.gen != xq.gen || (xs.dec < p + 60 && xs.dec < (unsigned)s_audio.xa.frameCount)) return;                // not read yet: the stream waits
	gl = vol15(s_audio.xa.volumeLeft) * vol15(s_audio.masterVolumeLeft) >> 15; gr = vol15(s_audio.xa.volumeRight) * vol15(s_audio.masterVolumeRight) >> 15; if (!s_audio.cdMixEnabled) gl = gr = 0;
	for (i = 0; i < BLK; i++) { const s16 *a = xring[p & (XR - 1)], *b = xring[(p + 1) & (XR - 1)]; int k = f >> 2, l = (a[0] + ((b[0] - a[0]) * k >> 14)) * gl >> 10, q = (a[1] + ((b[1] - a[1]) * k >> 14)) * gr >> 10;
		m[i][0] += l; m[i][1] += q; if (s_audio.cdReverbEnabled) { r[i][0] += l; r[i][1] += q; } f += XSTEP; p += f >> 16; f &= 0xffff; }
	xpos = p; xfrac = f; s_audio.xa.outputFrame += TICKS; if (p >= (unsigned)s_audio.xa.frameCount) s_audio.xa.active = 0; }

// the envelope TICKS further: ticks that only count are taken in one go, the others by the original function
static void envelope(struct NativeAudioVoice *v) { int n = TICKS;
	while (n > 0 && v->adsrPhase != NATIVE_AUDIO_ADSR_OFF) { int sh, ex = 0; unsigned inc = 0x8000, k;
		switch (v->adsrPhase) {
		case NATIVE_AUDIO_ADSR_ATTACK: if ((v->attr.ar & 0x7f) == 0x7f) return; sh = v->attr.ar >> 2 & 31; ex = NativeAudio_AdsrModeIsExponential(v->attr.a_mode); break;
		case NATIVE_AUDIO_ADSR_DECAY: sh = v->attr.dr & 15; break;
		case NATIVE_AUDIO_ADSR_SUSTAIN: if ((v->attr.sr & 0x7f) == 0x7f) return; sh = v->attr.sr >> 2 & 31; ex = NativeAudio_AdsrModeIsExponential(v->attr.s_mode) && !NativeAudio_AdsrModeIsDecreasing(v->attr.s_mode); if (!NativeAudio_AdsrModeIsDecreasing(v->attr.s_mode) ? v->adsrLevel >= NATIVE_AUDIO_ADSR_MAX : v->adsrLevel == 0) return; break;
		default: if ((v->attr.rr & 31) == 31 && v->adsrLevel > 0) return; sh = v->attr.rr & 31; }
		if (sh > 11) inc >>= sh - 11; if (ex && v->adsrLevel > 0x6000) { if (sh >= 11) inc >>= 2; else if (sh == 10) inc >>= 1; } if (!inc) inc = 1;
		k = (0x8000 - v->adsrCounter + inc - 1) / inc;                                  // the k-th tick from now changes the level
		if ((int)k > n) { v->adsrCounter += inc * n; return; }
		v->adsrCounter += inc * (k - 1); n -= k; NativeAudio_AdsrAdvance(v); } }

// Notes of the music get the SPU's own four point curve (most instruments are low rate samples, they sound harsh without it), effects two points.
extern unsigned g_musicVoices; static s16 gt[256][4];
static void gaussInit(void) { int i; for (i = 0; i < 256; i++) { gt[i][0] = s_gaussTable[0xff - i]; gt[i][1] = s_gaussTable[0x1ff - i]; gt[i][2] = s_gaussTable[0x100 + i]; gt[i][3] = s_gaussTable[i]; } }
static void voice(struct NativeAudioVoice *v) { int music = g_musicVoices >> (v - s_audio.voices) & 1;
	int e0 = v->adsrLevel, e1, vl = vol15(v->attr.volume.left) * vol15(s_audio.masterVolumeLeft) >> 15, vr = vol15(v->attr.volume.right) * vol15(s_audio.masterVolumeRight) >> 15, i = 0, l, r, dl, dr, rev = v->reverb;
	unsigned step = v->attr.pitch, c; s16 tt[31], *t = tt + 2; envelope(v); e1 = v->adsrLevel; if (!step) return;
	if (step > NATIVE_AUDIO_PITCH_STEP_MAX) step = NATIVE_AUDIO_PITCH_STEP_MAX; step *= 2; c = v->stream.pitchCounter;
	l = e0 * vl >> 7; r = e0 * vr >> 7; dl = ((e1 * vl >> 7) - l) / BLK; dr = ((e1 * vr >> 7) - r) / BLK;                   // gain, 1 << 23 = full
	for (;;) { int (*m)[2] = mixb + i, (*q)[2] = revb + i; int quiet = !(l | r | dl | dr);
		if (c < NATIVE_AUDIO_PITCH_BLOCK_SPAN) {
			if (quiet) while (i < BLK && c < NATIVE_AUDIO_PITCH_BLOCK_SPAN) { c += step; i++; }
			else { tt[0] = v->stream.hist[0]; tt[1] = v->stream.hist[1]; t[0] = v->stream.hist[2]; memcpy(t + 1, v->stream.decoded, 56);
				if (music) while (i < BLK && c < NATIVE_AUDIO_PITCH_BLOCK_SPAN) { const s16 *p = tt + (c >> 12), *k = gt[c >> 4 & 255]; int s = (p[0] * k[0] + p[1] * k[1] + p[2] * k[2] + p[3] * k[3]) >> 15, a = s * (l >> 8) >> 10, b = s * (r >> 8) >> 10; (*m)[0] += a; (*m)[1] += b; if (rev) { (*q)[0] += a; (*q)[1] += b; } m++; q++; l += dl; r += dr; c += step; i++; }
				else
				if (rev) while (i < BLK && c < NATIVE_AUDIO_PITCH_BLOCK_SPAN) { const s16 *p = t + (c >> 12); int s = p[0] + ((p[1] - p[0]) * (int)(c & 4095) >> 12), a = s * (l >> 8) >> 10, b = s * (r >> 8) >> 10; (*m)[0] += a; (*m)[1] += b; (*q)[0] += a; (*q)[1] += b; m++; q++; l += dl; r += dr; c += step; i++; }
				else while (i < BLK && c < NATIVE_AUDIO_PITCH_BLOCK_SPAN) { const s16 *p = t + (c >> 12); int s = p[0] + ((p[1] - p[0]) * (int)(c & 4095) >> 12); (*m)[0] += s * (l >> 8) >> 10; (*m)[1] += s * (r >> 8) >> 10; m++; l += dl; r += dr; c += step; i++; } } }
		while (c >= NATIVE_AUDIO_PITCH_BLOCK_SPAN) { c -= NATIVE_AUDIO_PITCH_BLOCK_SPAN; if (!NativeAudio_VoiceStreamAdvanceBlock(v)) { NativeAudio_AdsrForceOff(v); v->stream.pitchCounter = 0; return; } }
		if (i >= BLK) break; }
	v->stream.pitchCounter = c; }

// the SPU's reverb works at 22050 Hz itself: one step per output frame
static int rMode = -1, rOff[NATIVE_AUDIO_REV_REG_COUNT]; static const s16 *rReg;
#define RW(i) ({ int w_ = cur + (i); w_ >= size ? w_ - size : w_; })
#define MU(a, b) ((int)((s64)(a) * (b) >> 15))
#define REFL(in, fb, wr) { int p_ = buf[RW(rOff[wr] + size - 1 >= size ? rOff[wr] - 1 : rOff[wr] + size - 1)]; int x_ = MU((in) + MU(buf[RW(rOff[fb])], vwall) - p_, viir) + p_; n_ = NativeAudio_Clamp16(x_); }
static void reverb(void) { struct NativeAudioReverbState *R = &s_audio.reverb; int size = R->sizeSamples, cur = R->cursor, i, j, n_, dl, dr, on = s_audio.reverbEnabled; s16 *buf = R->buffer;
	if (R->mode == SPU_REV_MODE_OFF || size < 64) return;
	if (rMode != R->mode) { rMode = R->mode; rReg = NativeAudio_FindReverbPreset(rMode)->reg; for (i = 0; i < NATIVE_AUDIO_REV_REG_COUNT; i++) { rOff[i] = ((u16)rReg[i] * 4) % size; } }
	const s16 *g = rReg; int vwall = g[NATIVE_AUDIO_REV_VWALL], viir = g[NATIVE_AUDIO_REV_VIIR];
	dl = MU(s_audio.reverbAttr.depth.left, 0x8000); dr = s_audio.reverbAttr.depth.right;
#define G(x) g[NATIVE_AUDIO_REV_##x]
#define O(x) rOff[NATIVE_AUDIO_REV_##x]
	for (i = 0; i < BLK; i++) { int out[2], a, b, c, d;
		int lin = MU(NativeAudio_Clamp16(revb[i][0] >> 5), G(VLIN)), rin = MU(NativeAudio_Clamp16(revb[i][1] >> 5), G(VRIN));
		REFL(lin, NATIVE_AUDIO_REV_DLSAME, NATIVE_AUDIO_REV_MLSAME) a = n_; REFL(rin, NATIVE_AUDIO_REV_DRSAME, NATIVE_AUDIO_REV_MRSAME) b = n_;
		REFL(lin, NATIVE_AUDIO_REV_DRDIFF, NATIVE_AUDIO_REV_MLDIFF) c = n_; REFL(rin, NATIVE_AUDIO_REV_DLDIFF, NATIVE_AUDIO_REV_MRDIFF) d = n_;
		if (on) { buf[RW(O(MLSAME))] = a; buf[RW(O(MRSAME))] = b; buf[RW(O(MLDIFF))] = c; buf[RW(O(MRDIFF))] = d; }
		for (j = 0; j < 2; j++) { int x = MU(buf[RW(rOff[NATIVE_AUDIO_REV_MLCOMB1 + j])], G(VCOMB1)) + MU(buf[RW(rOff[NATIVE_AUDIO_REV_MLCOMB2 + j])], G(VCOMB2)) + MU(buf[RW(rOff[NATIVE_AUDIO_REV_MLCOMB3 + j])], G(VCOMB3)) + MU(buf[RW(rOff[NATIVE_AUDIO_REV_MLCOMB4 + j])], G(VCOMB4)), k;
			for (k = 0; k < 2; k++) { int m = rOff[(k ? NATIVE_AUDIO_REV_MLAPF2 : NATIVE_AUDIO_REV_MLAPF1) + j], q = m - (k ? O(DAPF2) : O(DAPF1)), y, st, vv = k ? G(VAPF2) : G(VAPF1); if (q < 0) q += size; y = buf[RW(q)]; st = NativeAudio_Clamp16(x - MU(y, vv)); if (on) buf[RW(m)] = st; x = MU(st, vv) + y; }
			out[j] = NativeAudio_Clamp16(x); }
		mixb[i][0] += MU(out[0], dl) << 5; mixb[i][1] += MU(out[1], dr) << 5; if (++cur >= size) cur = 0; }
	R->cursor = cur; }

#ifndef CTR_PHONE
extern int g_noxa;
#endif
// The music driver's ticks (59.817 Hz) fall between the blocks, at their exact place in the sound, whatever the picture does.
int game_sound_tick(void);
static void driver(void) { static unsigned acc; static int due; int i; acc += BLK * 59817; if (acc >= 22050000) { acc -= 22050000; if (due < 8) due++; }
	if (!vsync_callback) due = 0;
	for (i = 0; due; ) { if (game_sound_tick()) due--; else if (i++ < 4) plat_snd_wait(); else break; } }
void snd_render(short *out, int frames) { int i;
#ifndef CTR_PHONE
	if (g_noxa) s_audio.xa.active = 0;
#endif
	for (; frames >= BLK; frames -= BLK, out += BLK * 2) {
		if (!s_audio.init) { memset(out, 0, BLK * 4); continue; }
		driver(); xaFill(); NativeAudio_LockOutput(); memset(mixb, 0, sizeof mixb); memset(revb, 0, sizeof revb);
		xaMix(); if (!s_audio.muted) for (i = 0; i < NATIVE_AUDIO_SPU_VOICE_COUNT; i++) { struct NativeAudioVoice *v = &s_audio.voices[i]; if (v->active && v->stream.valid && v->adsrPhase != NATIVE_AUDIO_ADSR_OFF) voice(v); }
		reverb(); NativeAudio_UnlockOutput();
		for (i = 0; i < BLK; i++) { out[i * 2] = NativeAudio_Clamp16(mixb[i][0] >> 4); out[i * 2 + 1] = NativeAudio_Clamp16(mixb[i][1] >> 4); } } }          // >> 5 would be the console's level: twice as loud for the phone's speaker
#ifndef CTR_PHONE
int g_noxa; void snd_orig(short *out, int n) { static s16 b[2]; s_audio.xa.active = 0; for (; n > 0; n--, out += 2) { NativeAudio_RenderFramesNoLock(b, 1); int l = b[0], r = b[1]; NativeAudio_RenderFramesNoLock(b, 1); out[0] = NativeAudio_Clamp16(l + b[0]); out[1] = NativeAudio_Clamp16(r + b[1]); } }       // the original mixer, for comparison (2 x as loud too)
void xa_test(const char *path, int ch, int stride, int stereo) { static s16 o[XA_SECTOR_MAX_SAMPLES]; struct NativeAudioXaDecodeState st; int f = open(path, O_RDONLY), n, i, mx = 0, k; double e = 0, p = 0; memset(&st, 0, sizeof st); memset(&xs, 0, sizeof xs); xq.stereo = stereo;
	for (n = 0; n < 40 && xf_read(f, (ch + n * stride) * 2352, xsec, 2352) == 2352; n++) { struct NativeAudioPcmBuffer b = { o, 0, XA_SECTOR_MAX_SAMPLES }; unsigned d0 = xs.dec; stereo ? NativeAudio_DecodeXASectorStereo(xsec, 16, &st, &b) : NativeAudio_DecodeXASectorMono(xsec, 16, &st, &b); xaSector();
		for (i = 0; i < 4032; i++) { k = stereo ? xring[(d0 + i / 2) & (XR - 1)][i & 1] : xring[(d0 + i) & (XR - 1)][0]; k -= o[i]; if (k < 0) k = -k; if (k > mx) mx = k; e += (double)k * k; p += (double)o[i] * o[i]; } }
	printf("xa %s: %d sectors, largest difference %d, error power / signal power %.2e\n", path, n, mx, e / (p + 1)); }
#endif
