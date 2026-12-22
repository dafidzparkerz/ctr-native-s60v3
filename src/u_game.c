// decompiled game code (../ctr-src/ctr-native)
#include "pre.h"
#include "plat_api.h"
// The music's sequencer is a 60 Hz interrupt on the console. Here the sound thread runs it, counted in samples (snd.c), and not the picture's loop:
// at 20 pictures a second the notes came three at a time. "name(void)" (declaration, definition) and "name()" (call) get different text.
#define BARRIER __asm__ volatile("" ::: "memory")
#define HPU_ ((void)0)
#define HPU_void howl_update_real(void)
#define howl_PlayAudio_Update(...) HPU_##__VA_ARGS__
#define SCE_ ({ Smart_Enter_real(); BARRIER; })
#define SCE_void Smart_Enter_real(void)
#define Smart_EnterCriticalSection(...) SCE_##__VA_ARGS__
#define SCX_ ({ BARRIER; Smart_Exit_real(); BARRIER; })
#define SCX_void Smart_Exit_real(void)
#define Smart_ExitCriticalSection(...) SCX_##__VA_ARGS__
#include "game/game_unity.h"
// one tick of the sound driver; 0: the game is changing the channel lists at this moment, try again a little later
unsigned g_musicVoices;                                // voices that play (or let ring out) a note of the music
int game_sound_tick(void) { if (*(volatile s32 *)&criticalSectionCount) return 0; BARRIER; howl_update_real(); BARRIER;
	{ struct ChannelStats *c; for (c = (struct ChannelStats *)channelTaken.first; c; c = c->link.links.next) { if (c->type == HOWL_CHANNEL_TYPE_MUSIC) g_musicVoices |= 1u << c->channelID; else g_musicVoices &= ~(1u << c->channelID); } } return 1; }

// ---- this port: straight to a track (tests), called once per picture -------------------------------------------------
int g_testLevel = -1, g_testMode = 0x400000;          // 0x400000 arcade, 0x20000 time trial
int g_testBot;                                          // tests: laps the game's own AI drives for the player, then the race ends
// ---- cheats chosen in the launcher: the game's own flags, set again for every picture because its menus clear some of them ---------------------------
int g_optCheat, g_optUnlock;                            // CHEAT_* bits; 1 characters, 2 tracks
static void cheats(void) { GAME_TRACKER->gameMode2 |= g_optCheat & CHEAT_ALL; if (g_optUnlock & 1) gameSave.progress.unlocks[0] |= UNLOCK_CHARACTERS; if (g_optUnlock & 2) gameSave.progress.unlocks[0] |= GAME_UNLOCK_TRACKS_MASK; }

// ---- one key for a corner: hop, slide and the three boosts at the right moment ---------------------------------------------------------------------
// While PAD_MACL / PAD_MACR is held: gas, steering and R1. Sliding, L1 is tapped just before the meter is full. After the third boost R1 is let go for
// one picture and the next slide begins. Runs once per picture (the game looks at its buttons that often), g_macroPad goes to padWrite.
unsigned g_macroPad; int Platform_PollInput(void);
static int driving(void) { return mainGameState == 3 && g_loadingStage == LOAD_IDLE && !(GAME_TRACKER->gameMode1 & (PAUSE_ALL | DEBUG_MENU | START_OF_RACE | MAIN_MENU | END_OF_RACE | GAME_CUTSCENE | LOADING)); }
static void macro(void) {
	static int hop, tapped, last; unsigned in = plat_buttons(), m = in & (PAD_MACL | PAD_MACR), out = 0; struct Driver *d = GAME_TRACKER->drivers[0]; int dt = GAME_TRACKER->elapsedTimeMS;
	if (!m || m == (PAD_MACL | PAD_MACR) || !driving() || !d || (d->actionsFlagSet & ACTION_BOT)) { hop = tapped = 0; if (g_macroPad) { g_macroPad = 0; Platform_PollInput(); } return; }
	out = m == PAD_MACL ? PAD_LEFT : PAD_RIGHT; if (!(in & PAD_SQR)) out |= PAD_X;
	if (d->kartState == KS_DRIFTING) {
		int left = d->turbo_MeterRoomLeft, high = d->const_turboLowRoomWarning << 5;
		hop = 0; if (in & (m == PAD_MACL ? PAD_RIGHT : PAD_LEFT)) out &= ~(PAD_LEFT | PAD_RIGHT);             // the other way on the pad opens the curve
		if (d->KartStates.Drifting.numBoostsAttempted < 3 || d->turbo_MeterRoomLeft) { out |= PAD_R1; if (!tapped && left > 0 && left < high && left <= dt * 2 + 16) { out |= PAD_L1; tapped = 1; } else tapped = 0; }
		else tapped = 0;                                                      // all three used: end this slide
	} else { tapped = 0;                                                      // a hop needs a fresh R1: let go after a slide, a crash, or 0.8 s without one
		if (d->kartState != KS_NORMAL || last != KS_NORMAL || hop >= 32 * 24) hop = 0; else { hop += dt; out |= PAD_R1; } }
	last = d->kartState;
	g_macroPad = out; Platform_PollInput(); }
void game_hook(void) {
	cheats(); macro();
	if (g_testBot && g_testLevel >= 0 && mainGameState == 3 && g_loadingStage == LOAD_IDLE && GAME_TRACKER->levelID == g_testLevel && !(GAME_TRACKER->gameMode1 & (START_OF_RACE | GAME_CUTSCENE | LOADING | END_OF_RACE)) && GAME_TRACKER->drivers[0] && GAME_TRACKER->trafficLightsTimer <= 0) {
		GAME_TRACKER->numLaps = g_testBot; if (!(GAME_TRACKER->drivers[0]->actionsFlagSet & ACTION_BOT)) BOTS_Driver_Convert(GAME_TRACKER->drivers[0]); }
	static int done; if (g_testLevel < 0 || done || mainGameState != 3 || g_loadingStage != LOAD_IDLE) return;
	if (++done, GAME_TRACKER->levelID != NAUGHTY_DOG_CRATE) return;
	GAME_TRACKER->gameMode1 &= ~(BATTLE_MODE | ADVENTURE_MODE | TIME_TRIAL | ADVENTURE_ARENA | ARCADE_MODE | ADVENTURE_CUP);
	GAME_TRACKER->gameMode1 |= g_testMode; GAME_TRACKER->numLaps = 3; GAME_TRACKER->numPlyrNextGame = 1; GAME_TRACKER->currLEV = g_testLevel;
	{ int i; for (i = 0; i < 8; i++) g_characterIDs[i] = i; }
	GAME_TRACKER->arcadeDifficulty = 0x50; GAME_TRACKER->originalEventTime = 0; MainRaceTrack_RequestLoad(g_testLevel);
}
// 1 while the player drives in a race (automatic throttle)
int game_racing(void) { return mainGameState == 3 && g_loadingStage == LOAD_IDLE && !(GAME_TRACKER->gameMode1 & (PAUSE_ALL | DEBUG_MENU | BATTLE_MODE | START_OF_RACE | MAIN_MENU | ADVENTURE_ARENA | END_OF_RACE | GAME_CUTSCENE | LOADING)); }
int game_level(void) { return GAME_TRACKER ? GAME_TRACKER->levelID : -1; }
