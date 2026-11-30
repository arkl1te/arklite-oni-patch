/* Sound, Music and Voice volume: replaces Options > Overall Volume with three sliders.
 *
 * Mixing. Every channel volume reaches DirectSound through SSrChannel_SetVolume (0x485480,
 * 21 call sites), which we route through a function that applies the slider of the category
 * of the play that owns the channel. Plays (0x58-byte structs at 0x5eb728) hold their channels at
 * +0xc/+0x10 and their play id at +0. Play ids are tagged where the engine starts them:
 *   - Music: the main menu music (0x512798) and sound_music_start (0x5144de, the handler it
 *     shares with sound_ambient_start, so we wrap the sound_music_start registration).
 *   - Voice: scripted dialog, sound_dialog_play* (0x5141f6); the lines of g_scriptVoices, which
 *     Bungie's scripts start with sound_ambient_start; and character speech: civilians,
 *     neutral lines, gifts, chr_talk, vocalizations and taunts. Speech is positional: it goes
 *     through OSrInGameDialog_Play (0x5125c0) to OSrAmbient_Start, which can start the play
 *     later (0x512062) under a new id, so speech is told by its ambient (play +8), not its id.
 *   - Sound: everything else (impulse sounds, pain, ambients, level sound objects).
 * A new play sets its first channel volume inside the start call, before it stores the
 * channel, so we also wrap the play update (0x480c20, 5 call sites) to know which play is
 * being updated.
 *
 * The persisted Overall Volume (persist.dat, getter 0x50f120) is no longer used: the sound
 * init that applied it to the master volume (0x51497f) gets 1.0, and Bink movies (15 reads
 * in 0x488000..0x489800) follow the Music volume. The master volume itself (0x5eb71c) is
 * left alone, since the engine uses it for its own fades.
 *
 * The music player (music.c) starts its own plays here (volume_music_start: Music, never the
 * level's) and silences the level's music, the plays sound_music_start started, only at
 * DirectSound: the scripts' plays run on unheard (volume_level_mute). It pauses
 * either kind's channels (volume_music_pause) as the pause menu does each channel (0x484620, and
 * 0x4849a0 to play it again), and reads which level music plays now (volume_level_music_now).
 *
 * Options dialog (0x98, proc 0x4d25c0). The stock item 102 (Overall Volume) becomes Sound
 * Volume; Music (111) and Voice (112) are cloned from it below, and the three rows are
 * spread over the Sound box. Values (0..100) are saved in Arklite.ini, [volume]. */
#include "arklite.h"

enum { CAT_SOUND, CAT_MUSIC, CAT_VOICE, CAT_COUNT };

/* ---- Engine ---------------------------------------------------------------------------- */

#define SSgEnabled       (*(u8 *)0x5eb757)
#define SSgPlays         (*(u8 **)0x5eb728)
#define SSgPlayCount     (*(u32 *)0x5eb720)
#define SScPlaySize      0x58
#define SSmPlay_ID(p)    (*(u32 *)(p))
#define SSmPlay_State(p) (*(u32 *)((u8 *)(p) + 4))
#define SSmPlay_Ambient(p) (*(void **)((u8 *)(p) + 8))
#define SSmPlay_Chan1(p) (*(u8 **)((u8 *)(p) + 0xc))
#define SSmPlay_Chan2(p) (*(u8 **)((u8 *)(p) + 0x10))
/* Two channel pools, 0x10c bytes each; +0x3c = volume last computed by the engine */
#define SSgChannels1     (*(u8 **)0x5eb74c)
#define SSgChannelCount1 (*(u32 *)0x63f390)
#define SSgChannels2     (*(u8 **)0x5eb750)
#define SSgChannelCount2 (*(u32 *)0x63f388)
#define SScChannelSize   0x10c
#define SSmChannel_Volume(c) (*(float *)((u8 *)(c) + 0x3c))
#define SSgLock          (*(void **)0x63f394)
#define SSrLock          ((void (ONI_FC *)(void *))0x487070)
#define SSrUnlock        ((void (ONI_FC *)(void *))0x487060)

/* ECX channel, EDX unused, linear volume on the stack. It hands DirectSound
 * 3333 * volume - 3333 hundredths of a dB (truncated), or silence for volume <= 0.05. */
#define SSrChannel_SetVolume ((void (ONI_FC *)(u8 *, u32, float))0x485480)
#define SScChannel_MinVolume 0.05f
#define SSmChannel_Buffer(c) (*(void ***)((u8 *)(c) + 0x58))   /* IDirectSoundBuffer */
#define DSrBuffer_SetVolume(b) (*(long (__stdcall **)(void *, long))(*(u8 **)(b) + 0x3c))
#define DSBVOLUME_MIN        (-10000)
#define SSrPlay_Update       ((u32 (ONI_FC *)(u8 *, u32))0x480c20)
/* ECX channel: IDirectSoundBuffer::Stop with the channel marked paused (+0x1b bit 4), and Play again
 * (both only for a channel playing, +0x1b bit 0: the pause menu's 0x4835d0 and 0x483660 loops) */
#define SSrChannel_Pause     ((void (ONI_FC *)(u8 *))0x484620)
#define SSrChannel_Resume    ((void (ONI_FC *)(u8 *))0x4849a0)
#define SSmChannel_Playing(c) ((c)[0x1b] & 1)
#define SSmChannel_Paused(c)  ((c)[0x1b] >> 4 & 1)
/* A play's stage (+4): 0 none, 1 done, 2 start, 3-4 in sound, 5-6 body, 7 body stopping, 8-9 out
 * sound, 10 not audible, 11 detail only (BFW_SoundSystem2.c SScPAStage_*) */
#define SS_STAGE_STOPPING    7
#define SS_STAGE_OUT_PLAYING 9
/* ECX ambient, EDX &volume; returns the play id or -1 */
#define SSrAmbient_Start2D   ((u32 (ONI_FC *)(void *, float *))0x4823a0)
/* ECX ambient, EDX position, 4 optional pointers on the stack (ret 0x10) */
#define OSrAmbient_Start     ((u32 (ONI_FC *)(void *, void *, void *, void *, void *, void *))0x511730)
/* Script handler shared by sound_music_start and sound_ambient_start (ret 0x10): the third
 * argument is the parameter array, {type, value} each, the sound's name the first value */
#define SLrSound_AmbientStart ((u16 (ONI_FC *)(u32, u32, u32, u32, u32, u32))0x514410)
#define SLcMusicStartPushAddr 0x512e60
#define SLcAmbientStartPushAddr 0x513026
/* Persisted Overall Volume, 0..1 */
#define ONrPersist_GetOverallVolume ((float (ONI_FC *)(void))0x50f120)
#define ONgPersist_OverallVolume    (*(float *)0x5ed380)

static const u32 g_setVolumeCalls[] = {
	0x47fa49, 0x4806ae, 0x480813, 0x4810ab, 0x4810de, 0x48134f, 0x481368, 0x481418, 0x481431,
	0x481981, 0x4819e1, 0x4819ef, 0x482162, 0x4821cd, 0x4825d8, 0x4825e5, 0x48264d, 0x48357a,
	0x4835b5, 0x483d0a, 0x483d8d,
};
static const u32 g_playUpdateCalls[] = { 0x480c04, 0x481dfb, 0x48237d, 0x48379d, 0x483dc7 };
static const u32 g_movieVolumeCalls[] = {
	0x488125, 0x48813f, 0x488159, 0x48822e, 0x488248, 0x488262, 0x489340, 0x48935a, 0x489374,
	0x4896e7, 0x489701, 0x48971b, 0x4897a6, 0x4897c0, 0x4897da,
};
#define ONcSound_InitVolumeCall 0x51497f
#define ONcMenuMusic_StartCall  0x512798
#define ONcDialog_StartCall     0x5141f6
#define SLcAmbient_StartCall    0x5144de
#define ONcSpeech_AmbientStartCall 0x512630

/* Options dialog */
#define ONcOptions_Proc         0x4d25c0
#define ONcOptions_ProcPushAddr 0x4d2f26
#define ID_SOUND 102            /* the stock Overall Volume slider */
#define ID_MUSIC 111
#define ID_VOICE 112
#define cRowStep 25             /* row spacing in the Graphics box */

/* Slider class. Its proc sends mouse messages to 0x472db0 (ECX window, EDX msg, then the
 * global point packed x << 16 | y and the button flags). A press on the thumb starts a
 * drag; a press on the track pages by a tenth of the range, so 0..100 sliders could only
 * be clicked in steps of 10. We turn a press on the track of our sliders into a drag with
 * the thumb centred under the cursor.
 * While the button is held, the slider's timer (every 10 ticks) sends a press at the cursor
 * again, to repeat a page step. That press also comes during a drag, and the page parts reach a
 * pixel into the thumb, whose place is rounded down to whole pixels: dragged slowly, the cursor
 * sits on its edge and the value jumps a tenth of the range away and back. On every slider, the
 * timer's press does nothing during a drag. */
#define WMrSlider_Mouse       ((void (ONI_FC *)(WMtWindow *, u32, u32, u32))0x472db0)
#define WMcSlider_MouseCall   0x472b45
#define WMcSlider_TimerCall   0x472b94
#define WMcMessage_MouseMove  0x1e
#define WMcMessage_MouseDown  0x1f
/* min, max, value, flags (bit 0 = pressed), dragging, grab x - thumb x, thumb x, thumb y, thumb width */
typedef struct { int min, max, value; u8 flags, dragging; short grab, thumb_x, thumb_y, thumb_w; } WMtSlider;
#define WMrWindow_GetData     ((WMtSlider *(ONI_FC *)(WMtWindow *, u32))0x474dc0)
#define WMrWindow_IsEnabled   ((u8 (ONI_FC *)(WMtWindow *))0x474d00)
#define WMrWindow_SetCapture  ((void (ONI_FC *)(WMtWindow *))0x474900)
/* global point -> window-local point */
#define WMrWindow_GlobalToLocal ((u8 (ONI_FC *)(WMtWindow *, const short *, short *))0x475060)
/* window, slider, part (4 = thumb), rect {left, top, right, bottom} */
#define WMrSlider_GetPartRect ((void (ONI_FC *)(WMtWindow *, WMtSlider *, u32, short *))0x4724c0)
#define WMrRect_Contains      ((u8 (ONI_FC *)(const short *, const short *))0x447ff0)

/* ---- Settings ------------------------------------------------------------------------------ */

static const char *const g_keys[CAT_COUNT] = { "sound", "music", "voice" };
static int  g_volume[CAT_COUNT] = { 100, 100, 100 };   /* 0..100 */
static int  g_loaded;

/* Runs on first use, after persist.dat is loaded: a missing key starts at the old Overall Volume. */
static void settings_load(void)
{
	float overall = ONgPersist_OverallVolume;
	int def;

	if (g_loaded) return;
	g_loaded = 1;
	if (!(overall >= 0.0f && overall <= 1.0f)) overall = 1.0f;
	def = (int)(overall * 100.0f + 0.5f);
	for (int c = 0; c < CAT_COUNT; c++) {
		int v = (int)GetPrivateProfileIntA("volume", g_keys[c], def, ini_path());
		g_volume[c] = v < 0 ? 0 : v > 100 ? 100 : v;
	}
	log_msg("volume: sound %d, music %d, voice %d", g_volume[CAT_SOUND], g_volume[CAT_MUSIC], g_volume[CAT_VOICE]);
}

static void settings_save(int c)
{
	char value[16];
	fmt(value, "%d", g_volume[c]);
	WritePrivateProfileStringA("volume", g_keys[c], value, ini_path());
}

/* Slider position -> attenuation in hundredths of a dB: 40 * log10(v / 100), i.e. the slider
 * sets amplitude (v / 100)^2. Half way is -12 dB, 10 is -40 dB, and it fades smoothly to
 * silence at 0. The slider used to scale the engine's linear volume, which the engine maps
 * to dB linearly and cuts to silence below 0.05: half way was already -17 dB and anything
 * under 5 was a sudden mute. */
static const short g_attenuation[101] = {
	-10000, -8000, -6796, -6092, -5592, -5204, -4887, -4620, -4388, -4183,
	-4000, -3834, -3683, -3544, -3415, -3296, -3184, -3078, -2979, -2885,
	-2796, -2711, -2630, -2553, -2479, -2408, -2340, -2275, -2211, -2150,
	-2092, -2035, -1979, -1926, -1874, -1824, -1775, -1727, -1681, -1636,
	-1592, -1549, -1507, -1466, -1426, -1387, -1349, -1312, -1275, -1239,
	-1204, -1170, -1136, -1103, -1070, -1039, -1007, -977, -946, -917,
	-887, -859, -830, -803, -775, -748, -722, -696, -670, -645,
	-620, -595, -571, -547, -523, -500, -477, -454, -432, -409,
	-388, -366, -345, -324, -303, -282, -262, -242, -222, -202,
	-183, -164, -145, -126, -107, -89, -71, -53, -35, -17,
	0,
};

/* The same curve as a linear gain, for Bink */
static float gain(int c) { return g_volume[c] * g_volume[c] * 0.0001f; }

/* ---- Categories ------------------------------------------------------------------------------ */

#define MAX_TAGS 64
static struct { u32 id; u8 cat; } g_tags[MAX_TAGS];   /* play ids are never reused (counter at 0x5eb70c) */
static u32 g_ntags;
static u8 *g_play;          /* play being updated by SSrPlay_Update */
static int g_starting;      /* category of the play being started, CAT_SOUND if none */
static int g_scriptCat;     /* category of what sound_music_start or sound_ambient_start plays */
/* the music kept through net.c's reloads ("The music through net.c's reloads") */
static u32 g_keepId = 0xffffffffu, g_keepUntil, g_keepFadeAt;
static void *g_keepAmbient;
static int g_keepArmed, g_keepOwn, g_keepMatched;
static char g_keepName[32];

/* Ambients played as speech: a line is live while its ambient is here, and a character says far
 * fewer lines at once than this. Ambients are in level 0, so the pointers stay good. */
#define MAX_SPEECH 64
static void *g_speech[MAX_SPEECH];
static u32 g_nspeech;

/* Spoken lines that the level scripts start with sound_ambient_start */
static const char *const g_scriptVoices[] = { "c00_01_98shinatama" };

static void tag_play(u32 id, int cat)
{
	if (id == 0xffffffff || cat == CAT_SOUND) return;
	g_tags[g_ntags % MAX_TAGS].id = id;
	g_tags[g_ntags % MAX_TAGS].cat = (u8)cat;
	g_ntags++;
}

static void speech_add(void *ambient)
{
	for (u32 i = 0; i < MAX_SPEECH && i < g_nspeech; i++)
		if (g_speech[i] == ambient) return;
	g_speech[g_nspeech++ % MAX_SPEECH] = ambient;
}

static int play_category(u8 *play)
{
	u32 id = SSmPlay_ID(play);
	void *ambient = SSmPlay_Ambient(play);
	for (u32 i = 0; i < MAX_TAGS && i < g_ntags; i++)
		if (g_tags[i].id == id) return g_tags[i].cat;
	for (u32 i = 0; i < MAX_SPEECH && i < g_nspeech; i++)
		if (g_speech[i] == ambient) return CAT_VOICE;
	return CAT_SOUND;
}

/* The channel's category, and the play that owns it (0 if none found) */
static int channel_category_play(u8 *channel, u8 **owner)
{
	u8 *play = g_play;

	*owner = play;
	if (play && g_starting != CAT_SOUND) return g_starting;
	if (!play && SSgPlays) {
		for (u32 i = 0; i < SSgPlayCount; i++) {
			u8 *p = SSgPlays + i * SScPlaySize;
			if (SSmPlay_State(p) && (SSmPlay_Chan1(p) == channel || SSmPlay_Chan2(p) == channel)) {
				play = p;
				break;
			}
		}
	}
	*owner = play;
	if (play && music_play_owned(SSmPlay_ID(play))) return CAT_MUSIC;   /* (the player's: never left untagged) */
	if (play && SSmPlay_ID(play) == g_keepId) return CAT_MUSIC;          /* (nor the one kept through a reload) */
	return play ? play_category(play) : CAT_SOUND;
}

static int channel_category(u8 *channel)
{
	u8 *play;
	return channel_category_play(channel, &play);
}

int volume_channel_is_music(u8 *channel) { return channel_category(channel) == CAT_MUSIC; }

/* Music plays you can hear (a channel playing), but not the one with id except: the level's music
 * kept under the pause menu, for the fade when leaving the level (arklite.c) */
u32 volume_music_playing(u32 *ids, u32 max, u32 except)
{
	u32 n = 0;

	if (!SSgEnabled || !SSgPlays) return 0;
	SSrLock(SSgLock);
	for (u32 i = 0; i < SSgPlayCount && n < max; i++) {
		u8 *p = SSgPlays + i * SScPlaySize, *c1 = SSmPlay_Chan1(p), *c2 = SSmPlay_Chan2(p);
		if (!SSmPlay_State(p) || SSmPlay_ID(p) == except || play_category(p) != CAT_MUSIC) continue;
		if ((c1 && c1[0x1b] & 1) || (c2 && c2[0x1b] & 1)) ids[n++] = SSmPlay_ID(p);
	}
	SSrUnlock(SSgLock);
	return n;
}

/* ---- The music player (music.c) ---------------------------------------------------------- */

__declspec(dllimport) u32 WINAPI GetTickCount(void);
static volatile int g_levelMute;   /* the level's music silent (volume_level_mute) */
static int g_levelStarting;        /* sound_music_start's play is starting: the same */
#define MAX_LEVEL_PLAYS 16         /* a level starts one or two (a rollback's re-run may start one again) */
static u32 g_levelPlays[MAX_LEVEL_PLAYS] = { 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu,
                                             0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu,
                                             0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu,
                                             0xffffffffu };
static u32 g_nlevelPlays;

/* A play of the level's music: one sound_music_start started (ids are never reused), or the one
 * kept through a reload (by its id: the ring above can let go of it in a long session) */
static int level_music(u8 *play)
{
	u32 id = SSmPlay_ID(play);
	if (id == g_keepId && !g_keepOwn) return 1;
	for (u32 i = 0; i < MAX_LEVEL_PLAYS; i++)
		if (g_levelPlays[i] == id) return 1;
	return 0;
}

static int stage_alive(u32 stage)   /* meant to sound on: neither ended nor stopping */
{
	return stage >= 2 && (stage < SS_STAGE_STOPPING || stage > SS_STAGE_OUT_PLAYING);
}

/* The player's own play of ambient, at full volume as the menus' music starts (OSrMusic_Start
 * 0x512750): its play id, or 0xffffffff */
u32 volume_music_start(void *ambient)
{
	float volume = 1.0f;
	u32 id;

	if (!SSgEnabled) return 0xffffffffu;
	g_starting = CAT_MUSIC;   /* (its channels are Music before music.c knows the id) */
	id = SSrAmbient_Start2D(ambient, &volume);
	g_starting = CAT_SOUND;
	return id;
}

/* The play still meant to sound (not ended, not stopping) */
int volume_play_alive(u32 id)
{
	int alive = 0;

	if (!SSgEnabled || !SSgPlays || id == 0xffffffffu) return 0;
	SSrLock(SSgLock);
	for (u32 i = 0; i < SSgPlayCount; i++) {
		u8 *p = SSgPlays + i * SScPlaySize;
		if (SSmPlay_ID(p) == id && SSmPlay_State(p)) {
			alive = stage_alive(SSmPlay_State(p));
			break;
		}
	}
	SSrUnlock(SSgLock);
	return alive;
}

/* The play is still there (sounding, or its out sound) */
int volume_play_alive_or_ending(u32 id)
{
	int there = 0;

	if (!SSgEnabled || !SSgPlays || id == 0xffffffffu) return 0;
	SSrLock(SSgLock);
	for (u32 i = 0; i < SSgPlayCount; i++) {
		u8 *p = SSgPlays + i * SScPlaySize;
		if (SSmPlay_ID(p) == id && SSmPlay_State(p) >= 2) {
			there = 1;
			break;
		}
	}
	SSrUnlock(SSgLock);
	return there;
}

static int keep_twin(u8 *play);   /* ("The music through net.c's reloads") */

/* The level's music that plays now: the newest of its plays still meant to sound (its id, and its
 * ambient's name into name[32]); 0 if none */
int volume_level_music_now(u32 *id, char *name)
{
	u8 *best = 0;

	*id = 0xffffffffu;
	name[0] = 0;
	if (!SSgEnabled || !SSgPlays) return 0;
	SSrLock(SSgLock);
	for (u32 i = 0; i < SSgPlayCount; i++) {
		u8 *p = SSgPlays + i * SScPlaySize;
		if (!stage_alive(SSmPlay_State(p)) || !level_music(p) || keep_twin(p)) continue;
		if (!best || SSmPlay_ID(p) - SSmPlay_ID(best) < 0x80000000u) best = p;   /* (ids count up) */
	}
	if (best) {
		*id = SSmPlay_ID(best);
		if (SSmPlay_Ambient(best)) str_cpy(name, 32, (const char *)SSmPlay_Ambient(best));   /* SStAmbient +0: its name */
	}
	SSrUnlock(SSgLock);
	return best != 0;
}

/* Every channel of the player's plays (own) or of the level's music paused, or played again */
void volume_music_pause(int own, int pause)
{
	if (!SSgEnabled || !SSgPlays) return;
	SSrLock(SSgLock);
	for (u32 i = 0; i < SSgPlayCount; i++) {
		u8 *p = SSgPlays + i * SScPlaySize, *ch[2] = { SSmPlay_Chan1(p), SSmPlay_Chan2(p) };
		if (!SSmPlay_State(p) || (own ? !music_play_owned(SSmPlay_ID(p)) : !level_music(p))) continue;
		for (int k = 0; k < 2; k++) {
			u8 *c = ch[k];
			if (!c || !SSmChannel_Playing(c)) continue;
			if (pause && !SSmChannel_Paused(c)) SSrChannel_Pause(c);
			else if (!pause && SSmChannel_Paused(c)) SSrChannel_Resume(c);
		}
	}
	SSrUnlock(SSgLock);
}

static void refresh_channels(void);

/* The level's music silent (on) or heard again: its plays go on, unheard */
void volume_level_mute(int on)
{
	on = on != 0;
	if (g_levelMute == on) return;
	g_levelMute = on;
	refresh_channels();
}

/* ---- The music through net.c's reloads ----------------------------------------------------- */
/* A joiner loads its level 3-5 times on its way into a match (lobby, a level slot, the host's
 * level0, warm-up, match) and the host 2-3 times; every load stopped every sound and the level's
 * script started its music from the top, so players heard the track's start again and again (the
 * laptop, 2026-11-30). Now the music heard as net.c reloads (volume_keep_music) goes on through it:
 *   - its play is kept: the level unload's stops (ONrLevel_Unload 0x50555c, OSrLevel_Unload
 *     0x514d62) and the level start's (0x4f4d89, a level with a splash screen) stop everything
 *     else, as SSrStopAll does. Only when every sound its ambient can play (in, loop, detail, out)
 *     and its channels' sounds are level0's: a level's own are freed by the unload. A level0 swap
 *     calls SSrStopAll itself and stops it with the rest.
 *   - after the load the level's script starts its music as always (the same on every PC, a tick's
 *     work): the same ambient's new play runs unheard (DirectSound volume only, as the music
 *     player's mute) while the kept one is heard. Another track, the level's music stopped, or no
 *     music within KEEP_WAIT_MS: the kept one fades out over KEEP_FADE_MS and ends.
 *   - the music player's own track (music_heard_own) is kept the same way; music.c goes on with it.
 * Sound only: SS2's state is never game state (rollback.c keeps it out). */
#define SSrStopAll           ((void (ONI_FC *)(void))0x483710)
#define SSrChannel_Stop      ((void (ONI_FC *)(u8 *))0x485530)
#define SSrAmbient_Halt      ((void (ONI_FC *)(u32))0x481d90)   /* ECX the play: at once */
#define SSrAmbient_SetVolume ((void (ONI_FC *)(u32, u32, float, float))0x482000)   /* ECX the play, [volume], [seconds] */
#define SSmChannel_Sound(c)  (*(u8 **)((c) + 0x24))
#define AMB_GROUP(a, k)      (*(u8 **)((u8 *)(a) + 0x44 + (k) * 4))   /* detail, loop 1, loop 2, in, out */
#define GROUP_PERMS(g)       (*(u8 **)((g) + 0x30))                  /* UUtMemory_Array: +4 count, +0x10 data */
#define PERM_SOUND(p)        (*(u8 **)((p) + 0x14))                  /* 0x38-byte entries */
#define TM_INSTANCE_FILE(i)  (*(u8 **)((u8 *)(i) - 4))              /* an instance's file (its id before that) */
#define TMgLoadedFiles       ((u8 **)0x570198)                       /* level0_swap.c's */
#define TMgLoadedFileCount   (*(u16 *)0x57119c)
#define TM_FILE_LEVEL(f)     (*(u32 *)((f) + 0x20) >> 25)           /* the file's index: its level at bits 25-31 */
#define KEEP_WAIT_MS         10000
#define KEEP_FADE_MS         400
static const u32 g_stopAllCalls[] = { 0x50555c, 0x514d62, 0x4f4d89 };


static void keep_clear(void)
{
	g_keepId = 0xffffffffu;
	g_keepAmbient = 0;
	g_keepArmed = g_keepOwn = g_keepMatched = 0;
	g_keepFadeAt = g_keepUntil = 0;
}

/* A sound of level0's files (a loaded instance file of level 0 owns it) */
static int sound_level0(const u8 *sound)
{
	u8 *file;
	if (!sound) return 1;
	file = TM_INSTANCE_FILE(sound);
	for (u32 i = 0; i < TMgLoadedFileCount; i++)
		if (TMgLoadedFiles[i] == file) return TM_FILE_LEVEL(file) == 0;
	return 0;
}

/* Every sound the ambient can play is level0's (call under the sound lock) */
static int ambient_level0(const u8 *ambient)
{
	for (int k = 0; k < 5; k++) {
		u8 *g = AMB_GROUP(ambient, k), *perms, *data;
		if (!g || !(perms = GROUP_PERMS(g)) || !(data = *(u8 **)(perms + 0x10))) continue;
		for (u32 i = 0, n = *(u32 *)(perms + 4); i < n; i++)
			if (!sound_level0(PERM_SOUND(data + i * 0x38))) return 0;
	}
	return 1;
}

/* The kept play's twin: the same ambient's play the level's script started after the load */
static int keep_twin(u8 *play)
{
	return g_keepId != 0xffffffffu && !g_keepOwn && !g_keepFadeAt && play && SSmPlay_ID(play) != g_keepId &&
	       SSmPlay_Ambient(play) == g_keepAmbient && (level_music(play) || (g_levelStarting && play == g_play));
}

int volume_keeping(void) { return g_keepId != 0xffffffffu; }
int volume_kept_play(u32 id) { return id != 0xffffffffu && id == g_keepId; }

/* music.c's music_level_spawns: the level starts (its script's music comes now), the wait from here.
 * Not the load's end: a match's first tick waits for every PC to load. */
void volume_keep_level_starts(void)
{
	if (g_keepId != 0xffffffffu && !g_keepOwn) g_keepUntil = (GetTickCount() + KEEP_WAIT_MS) | 1;
}

/* net.c's reload_level: on (1) just before the level reloads, off (0) once it has */
void volume_keep_music(int on)
{
	u32 id, own, prev;
	u8 *play = 0;
	char name[32];
	const char *why = 0;

	if (!on) {
		g_keepArmed = 0;
		return;
	}
	/* the one kept through the last reload, if it's still the one heard: its twin is newer, unheard */
	prev = g_keepId != 0xffffffffu && !g_keepOwn && !g_keepFadeAt && volume_play_alive(g_keepId) ? g_keepId : 0xffffffffu;
	keep_clear();
	if (!SSgEnabled || !SSgPlays) return;
	id = music_heard_own();
	own = id != 0xffffffffu;
	if (!own && g_levelMute) return;   /* (the level's music unheard: nothing to keep) */
	if (!own && prev != 0xffffffffu) id = prev;
	else if (!own && !volume_level_music_now(&id, name)) return;
	SSrLock(SSgLock);
	for (u32 i = 0; i < SSgPlayCount; i++) {
		u8 *p = SSgPlays + i * SScPlaySize;
		if (SSmPlay_ID(p) == id && stage_alive(SSmPlay_State(p))) { play = p; break; }
	}
	if (play && SSmPlay_Ambient(play)) {
		u8 *c1 = SSmPlay_Chan1(play), *c2 = SSmPlay_Chan2(play);
		str_cpy(g_keepName, sizeof g_keepName, (const char *)SSmPlay_Ambient(play));
		if (!ambient_level0(SSmPlay_Ambient(play)) || (c1 && !sound_level0(SSmChannel_Sound(c1))) ||
		    (c2 && !sound_level0(SSmChannel_Sound(c2))))
			why = "its sounds aren't all level0's (the level's own go with the level)";
		else {
			g_keepId = id;
			g_keepAmbient = SSmPlay_Ambient(play);
			g_keepOwn = own;
			g_keepArmed = 1;
		}
	}
	SSrUnlock(SSgLock);
	if (g_keepArmed) log_msg("music: %s (play %u) goes on through the reload", g_keepName, id);
	else if (why) log_msg("music: %s starts again after the reload: %s", g_keepName, why);
}

/* SSrStopAll, the kept play and its channels left playing while net.c reloads */
static void ONI_FC stop_all_keep(void)
{
	u8 *keep = 0, *c1, *c2;
	u8 *pools[2] = { SSgChannels1, SSgChannels2 };
	u32 counts[2] = { SSgChannelCount1, SSgChannelCount2 };

	if (!g_keepArmed || !SSgEnabled || !SSgPlays) {
		SSrStopAll();
		return;
	}
	SSrLock(SSgLock);
	for (u32 i = 0; i < SSgPlayCount && !keep; i++) {
		u8 *p = SSgPlays + i * SScPlaySize;
		if (SSmPlay_ID(p) == g_keepId && SSmPlay_State(p)) keep = p;
	}
	if (!keep) {   /* (it ended meanwhile) */
		SSrUnlock(SSgLock);
		keep_clear();
		SSrStopAll();
		return;
	}
	c1 = SSmPlay_Chan1(keep);
	c2 = SSmPlay_Chan2(keep);
	for (u32 i = 0; i < SSgPlayCount; i++) {
		u8 *p = SSgPlays + i * SScPlaySize;
		if (SSmPlay_State(p) && SSmPlay_ID(p) != 0xffffffffu && SSmPlay_ID(p) != g_keepId) SSrAmbient_Halt(SSmPlay_ID(p));
	}
	for (int k = 0; k < 2; k++) {
		if (!pools[k]) continue;
		for (u32 i = 0; i < counts[k]; i++) {
			u8 *ch = pools[k] + i * SScChannelSize;
			if (ch == c1 || ch == c2) continue;
			SSrChannel_Stop(ch);
			SSmChannel_Sound(ch) = 0;
		}
	}
	SSrUnlock(SSgLock);
}

/* Every frame (music.c): after the load, the kept play goes on, hands over or fades out */
void volume_keep_frame(u32 now)
{
	u8 *twin = 0, *other = 0;
	const char *why = 0;

	/* (SS2 off: catching up and rollback's re-runs turn it off while they run, its plays go on) */
	if (g_keepId == 0xffffffffu || g_keepArmed || !SSgEnabled || !SSgPlays) return;
	if (g_keepFadeAt) {
		if ((int)(now - g_keepFadeAt) >= 0) {
			SSrAmbient_Halt(g_keepId);
			keep_clear();
			refresh_channels();
		}
		return;
	}
	if (!volume_play_alive(g_keepId)) {   /* (ended or stopping: SS2's own end) */
		keep_clear();
		refresh_channels();
		return;
	}
	if (g_keepOwn) {   /* the music player's: music.c goes on with it */
		keep_clear();
		return;
	}
	SSrLock(SSgLock);
	for (u32 i = 0; i < SSgPlayCount; i++) {
		u8 *p = SSgPlays + i * SScPlaySize;
		if (!stage_alive(SSmPlay_State(p)) || !level_music(p) || SSmPlay_ID(p) == g_keepId) continue;
		if (SSmPlay_Ambient(p) == g_keepAmbient) twin = p;
		else if (SSmPlay_ID(p) - g_keepId < 0x80000000u) other = p;   /* (newer: ids count up) */
	}
	SSrUnlock(SSgLock);
	if (other) why = "the level plays another track";
	else if (g_keepMatched && !twin) why = "the level's music stopped";
	else if (!g_keepMatched && !twin && g_keepUntil && (int)(now - g_keepUntil) >= 0) why = "the level started no music";
	if (why) {
		log_msg("music: %s fades out: %s", g_keepName, why);
		SSrAmbient_SetVolume(g_keepId, 0, 0.0f, KEEP_FADE_MS / 1000.0f);
		g_keepFadeAt = (now + KEEP_FADE_MS) | 1;
		refresh_channels();
	} else if (twin && !g_keepMatched) {
		g_keepMatched = 1;
		log_msg("music: the level started %s again (play %u): unheard, the one heard goes on", g_keepName, SSmPlay_ID(twin));
		refresh_channels();
	}
}

/* ---- Hooks -------------------------------------------------------------------------------- */

/* net.c's one loading popup while joining: every channel silent until it ends (volume_hush) */
static volatile int g_hush;
/* Leaving the level: hundredths of a dB taken off every Music channel (volume_music_fade) */
static volatile long g_musicFade;

/* The engine's own dB for the channel, plus the slider's attenuation */
static void ONI_FC channel_set_volume(u8 *channel, u32 unused, float volume)
{
	u8 *play;
	int cat = channel_category_play(channel, &play), v = g_hush ? 0 : g_volume[cat];
	long db, fade = cat == CAT_MUSIC ? g_musicFade : 0;

	/* the music player's choice: the level's music unheard (a starting play of its own isn't) */
	if (g_levelMute && cat == CAT_MUSIC && play && ((g_levelStarting && play == g_play) || level_music(play))) v = 0;
	if (cat == CAT_MUSIC && keep_twin(play)) v = 0;   /* (the music kept through a reload is heard) */

	if (v >= 100 && !fade) {
		SSrChannel_SetVolume(channel, unused, volume);
		return;
	}
	if (v <= 0 || !(volume > SScChannel_MinVolume)) {
		db = DSBVOLUME_MIN;
	} else {
		db = (long)(volume * 3333.0f) - 3333 + g_attenuation[v] + fade;
		if (db < DSBVOLUME_MIN) db = DSBVOLUME_MIN;
	}
	DSrBuffer_SetVolume(SSmChannel_Buffer(channel))(SSmChannel_Buffer(channel), db);
}

static u32 ONI_FC play_update(u8 *play, u32 edx)
{
	u8 *outer = g_play;
	u32 result;

	g_play = play;
	result = SSrPlay_Update(play, edx);
	g_play = outer;
	return result;
}

static u32 start_tagged(void *ambient, float *volume, int cat)
{
	u32 id;

	g_starting = cat;
	id = SSrAmbient_Start2D(ambient, volume);
	g_starting = CAT_SOUND;
	tag_play(id, cat);
	return id;
}

static u32 ONI_FC menu_music_start(void *ambient, float *volume) { return start_tagged(ambient, volume, CAT_MUSIC); }
static u32 ONI_FC dialog_start(void *ambient, float *volume)     { return start_tagged(ambient, volume, CAT_VOICE); }
static u32 ONI_FC script_ambient_start(void *ambient, float *volume)
{
	u32 id = start_tagged(ambient, volume, g_scriptCat);
	if (g_levelStarting && id != 0xffffffffu) g_levelPlays[g_nlevelPlays++ % MAX_LEVEL_PLAYS] = id;
	return id;
}

static u32 ONI_FC speech_start(void *ambient, void *position, void *a, void *b, void *c, void *d)
{
	speech_add(ambient);
	return OSrAmbient_Start(ambient, position, a, b, c, d);
}

static u16 ONI_FC sound_music_start(u32 ecx, u32 edx, u32 a, u32 b, u32 c, u32 d)
{
	const char *name = ((const char **)a)[1];
	u16 result;

	if (name) music_level_track(name);   /* the player lists it, whatever its name */
	g_scriptCat = CAT_MUSIC;
	g_levelStarting = 1;
	result = SLrSound_AmbientStart(ecx, edx, a, b, c, d);
	g_levelStarting = 0;
	g_scriptCat = CAT_SOUND;
	return result;
}

static u16 ONI_FC sound_ambient_start(u32 ecx, u32 edx, u32 a, u32 b, u32 c, u32 d)
{
	const char *name = ((const char **)a)[1];
	u16 result;

	for (unsigned i = 0; name && i < sizeof g_scriptVoices / sizeof g_scriptVoices[0]; i++)
		if (str_ieq_n(name, g_scriptVoices[i], 32)) g_scriptCat = CAT_VOICE;
	result = SLrSound_AmbientStart(ecx, edx, a, b, c, d);
	g_scriptCat = CAT_SOUND;
	return result;
}

static float ONI_FC sound_init_volume(void)
{
	settings_load();
	return 1.0f;
}

static float ONI_FC movie_volume(void)
{
	settings_load();
	return gain(CAT_MUSIC);
}

/* Re-send every channel's volume, so a slider change is heard at once. */
static void refresh_channels(void)
{
	u8 *pools[2] = { SSgChannels1, SSgChannels2 };
	u32 counts[2] = { SSgChannelCount1, SSgChannelCount2 };

	if (!SSgEnabled) return;
	SSrLock(SSgLock);
	for (int k = 0; k < 2; k++) {
		if (!pools[k]) continue;
		for (u32 i = 0; i < counts[k]; i++) {
			u8 *ch = pools[k] + i * SScChannelSize;
			channel_set_volume(ch, 0, SSmChannel_Volume(ch));
		}
	}
	SSrUnlock(SSgLock);
}

/* Silence while a joiner's loads and reloads run under one loading popup (net.c "One loading popup
 * while joining"): the level's music and sounds start on every load as always, unheard, and are
 * heard once it's over. Only the volume DirectSound gets; what plays is untouched. */
void volume_hush(int on)
{
	on = on != 0;
	if (g_hush == on) return;
	g_hush = on;
	refresh_channels();
}

/* The fade when leaving the level (arklite.c): db (hundredths, <= 0) off every Music channel, on
 * top of the engine's volume, and sent at once. The engine's own fades move its linear volume,
 * which it turns into dB linearly over just 33 dB and cuts below 0.05: its music fades only got
 * ~13 dB quieter and then stopped dead. 0 puts it back. */
void volume_music_fade(long db)
{
	if (g_musicFade == db) return;
	g_musicFade = db;
	refresh_channels();
}

/* Options > More... (options.c): 0 sound, 1 music, 2 voice; heard at once, saved when save is set (the dialog saves every change) */
int volume_get(int c)
{
	settings_load();
	return c >= 0 && c < CAT_COUNT ? g_volume[c] : 0;
}

void volume_set(int c, int v, int save)
{
	settings_load();
	if (c < 0 || c >= CAT_COUNT) return;
	g_volume[c] = v < 0 ? 0 : v > 100 ? 100 : v;
	if (save) settings_save(c);
	refresh_channels();
}

/* ---- Options dialog -------------------------------------------------------------------------- */

static int g_initializing;
static WMtWindow *g_sliders[CAT_COUNT];   /* in the open (or last) Options dialog */

static void ONI_FC slider_mouse(WMtWindow *w, u32 msg, u32 p1, u32 p2)
{
	short global[2] = { (short)(p1 >> 16), (short)p1 }, local[2], thumb[4];
	WMtSlider *s;
	int ours = 0;

	for (int c = 0; c < CAT_COUNT; c++) ours |= w == g_sliders[c];
	ours |= options_slider(w);   /* (every slider of the Options dialog) */
	if (msg != WMcMessage_MouseDown || !ours || !WMrWindow_IsEnabled(w) || !(s = WMrWindow_GetData(w, 0))
	    || !WMrWindow_GlobalToLocal(w, global, local)) {
		WMrSlider_Mouse(w, msg, p1, p2);
		return;
	}
	WMrSlider_GetPartRect(w, s, 4, thumb);
	if (s->dragging || WMrRect_Contains(thumb, local)) {
		WMrSlider_Mouse(w, msg, p1, p2);
		return;
	}
	/* What the stock press does, then a drag step to the cursor (it notifies the dialog) */
	s->flags |= 1;
	WMrWindow_SetFocus(w);
	WMrWindow_SetCapture(w);
	s->dragging = 1;
	s->grab = (short)-(s->thumb_w / 2);
	WMrSlider_Mouse(w, WMcMessage_MouseMove, p1, 1);
}

static void ONI_FC slider_timer_press(WMtWindow *w, u32 msg, u32 p1, u32 p2)
{
	WMtSlider *s = WMrWindow_GetData(w, 0);

	if (s && s->dragging) return;
	WMrSlider_Mouse(w, msg, p1, p2);
}

/* The label to the left of a control on the same row */
static WMtWindow *row_label(WMtWindow *dialog, WMtWindow *control)
{
	for (WMtWindow *w = WIN_FIRSTCHILD(dialog); w; w = WIN_NEXT(w))
		if (w != control && WIN_ID(w) == 0 && WIN_Y(w) == WIN_Y(control) && WIN_X(w) + WIN_W(w) <= WIN_X(control))
			return w;
	return 0;
}

static WMtWindow *clone_window(WMtWindow *src, const char *title, u32 id, int y, WMtWindow *dialog)
{
	WMtWindow *w = WMrWindow_New(WIN_CLASS(src), title, WIN_FLAGS(src), WIN_STYLE(src), id,
	                             WIN_X(src), y, WIN_W(src), WIN_H(src), dialog, 0);
	if (!w) return 0;
	WMrWindow_SetFontInfo(w, WIN_FONTINFO(src));
	win_insert_after(w, src);
	return w;
}

static void add_volume_rows(WMtWindow *dialog)
{
	WMtWindow *sound = WMrDialog_GetItemByID(dialog, ID_SOUND);
	WMtWindow *label = sound ? row_label(dialog, sound) : 0;
	WMtWindow *music, *voice;
	int y;

	if (!sound || WMrDialog_GetItemByID(dialog, ID_MUSIC)) return;
	settings_load();

	/* Sound one row up, Music where Overall Volume was, Voice one row down. */
	y = WIN_Y(sound);
	music = clone_window(sound, "music", ID_MUSIC, y, dialog);
	voice = clone_window(sound, "voice", ID_VOICE, y + cRowStep, dialog);
	if (label) {
		clone_window(label, "Music Volume:", 0, y, dialog);
		clone_window(label, "Voice Volume:", 0, y + cRowStep, dialog);
		WMrWindow_SetTitle(label, "Sound Volume:", 0x100);
		WMrWindow_SetLocation(label, WIN_X(label), y - cRowStep);
	} else {
		log_msg("options: Overall Volume label not found");
	}
	WMrWindow_SetLocation(sound, WIN_X(sound), y - cRowStep);

	WMrSlider_SetValue(sound, g_volume[CAT_SOUND]);
	if (music) { WMrSlider_SetRange(music, 0, 100); WMrSlider_SetValue(music, g_volume[CAT_MUSIC]); }
	if (voice) { WMrSlider_SetRange(voice, 0, 100); WMrSlider_SetValue(voice, g_volume[CAT_VOICE]); }
	if (!music || !voice) log_msg("options: WMrWindow_New failed");
	g_sliders[CAT_SOUND] = sound;
	g_sliders[CAT_MUSIC] = music;
	g_sliders[CAT_VOICE] = voice;
}

static u8 ONI_FC options_proc(WMtWindow *dialog, u32 msg, u32 p1, u32 p2)
{
	WMtDialogProc original = (WMtDialogProc)ONcOptions_Proc;
	u32 id = p1 & 0xffff;
	u8 handled;

	/* More...: Arklite's Options (options.c) over this one; then this page shows what it applied */
	if (msg == WMcMessage_Command && options_more_command(dialog, id, p1 >> 16)) return 1;
	if (msg == WMcMessage_Command && (id == ID_SOUND || id == ID_MUSIC || id == ID_VOICE)) {
		int c = id == ID_SOUND ? CAT_SOUND : id == ID_MUSIC ? CAT_MUSIC : CAT_VOICE;
		WMtWindow *slider = WMrDialog_GetItemByID(dialog, id);

		if ((p1 >> 16) == 1 && slider && !g_initializing) {
			int v = WMrSlider_GetValue(slider);
			if (v != g_volume[c]) {
				g_volume[c] = v < 0 ? 0 : v > 100 ? 100 : v;
				settings_save(c);
				refresh_channels();
			}
		}
		return 1;   /* never the stock handler, which writes Overall Volume to persist.dat */
	}

	g_initializing = msg == WMcMessage_InitDialog;
	handled = original(dialog, msg, p1, p2);
	if (msg == WMcMessage_InitDialog) {
		add_volume_rows(dialog);
		options_more_button(dialog);
	}
	g_initializing = 0;
	return handled;
}

/* For options.c's copy of the dialog: its Music and Voice rows, and a dialog's three sliders set
 * to the values in use (they become the sliders a click jumps on) */
void volume_dialog_rows(WMtWindow *dialog)
{
	g_initializing = 1;
	add_volume_rows(dialog);
	g_initializing = 0;
}

void volume_dialog_refresh(WMtWindow *dialog)
{
	static const u32 ids[CAT_COUNT] = { ID_SOUND, ID_MUSIC, ID_VOICE };
	settings_load();
	for (int c = 0; c < CAT_COUNT; c++) {
		g_sliders[c] = WMrDialog_GetItemByID(dialog, ids[c]);
		if (g_sliders[c]) WMrSlider_SetValue(g_sliders[c], g_volume[c]);
	}
}

/* ---- Install ------------------------------------------------------------------------------- */

void volume_install(void)
{
	int n = 0, total = 0;

	for (unsigned i = 0; i < sizeof g_setVolumeCalls / sizeof g_setVolumeCalls[0]; i++, total++)
		n += patch_call(g_setVolumeCalls[i], (u32)SSrChannel_SetVolume, (u32)channel_set_volume);
	for (unsigned i = 0; i < sizeof g_playUpdateCalls / sizeof g_playUpdateCalls[0]; i++, total++)
		n += patch_call(g_playUpdateCalls[i], (u32)SSrPlay_Update, (u32)play_update);
	for (unsigned i = 0; i < sizeof g_movieVolumeCalls / sizeof g_movieVolumeCalls[0]; i++, total++)
		n += patch_call(g_movieVolumeCalls[i], (u32)ONrPersist_GetOverallVolume, (u32)movie_volume);
	n += patch_call(ONcSound_InitVolumeCall, (u32)ONrPersist_GetOverallVolume, (u32)sound_init_volume);
	n += patch_call(ONcMenuMusic_StartCall, (u32)SSrAmbient_Start2D, (u32)menu_music_start);
	n += patch_call(ONcDialog_StartCall, (u32)SSrAmbient_Start2D, (u32)dialog_start);
	n += patch_call(SLcAmbient_StartCall, (u32)SSrAmbient_Start2D, (u32)script_ambient_start);
	n += patch_call(ONcSpeech_AmbientStartCall, (u32)OSrAmbient_Start, (u32)speech_start);
	n += patch_push_imm32(SLcMusicStartPushAddr, (u32)SLrSound_AmbientStart, (u32)sound_music_start);
	n += patch_push_imm32(SLcAmbientStartPushAddr, (u32)SLrSound_AmbientStart, (u32)sound_ambient_start);
	n += patch_push_imm32(ONcOptions_ProcPushAddr, ONcOptions_Proc, (u32)options_proc);
	n += patch_call(WMcSlider_MouseCall, (u32)WMrSlider_Mouse, (u32)slider_mouse);
	n += patch_call(WMcSlider_TimerCall, (u32)WMrSlider_Mouse, (u32)slider_timer_press);
	for (unsigned i = 0; i < sizeof g_stopAllCalls / sizeof g_stopAllCalls[0]; i++, total++)
		n += patch_call(g_stopAllCalls[i], (u32)SSrStopAll, (u32)stop_all_keep);
	total += 10;
	log_msg("volume: %d of %d patches applied (settings in %s)", n, total, ini_path());
}
