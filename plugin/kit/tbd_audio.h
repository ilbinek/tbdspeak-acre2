/* Copyright (c) 2026 ilbinek. SPDX-License-Identifier: MIT */
/* The C side of TBDSpeak's plugin API: for audio.wasm, the module of a plugin
 * that processes samples. (tbd_plugin.h is for main.wasm.) The example is robot.
 *
 * The C file, or C++ one, that includes it goes into the plugin's folder audio/ (Go
 * does not take it beside main.go) and has these:
 *
 *	int tbd_open(void);                    once, before the others; 0 if it cannot run
 *	TBD_VOICE void voice(int slot, int flags);   for the permission audio.voices
 *	TBD_MIX void mix(int flags);                 for audio.mix
 *
 * It is built with
 *
 *	tbdplugin build <the plugin's folder>
 *
 * There is no C library, and no need for one: no malloc (keep what you need in
 * static arrays), no files, no clock, no log. Both functions run while the sound
 * card waits. All voices of a frame, 20 ms, together have 1.5 ms with up to
 * eight of them, the mix half a millisecond, shared by all plugins that have
 * one. A module that takes longer is stopped.
 */
#ifndef TBD_AUDIO_H
#define TBD_AUDIO_H

#ifdef __cplusplus
extern "C" {
#endif

#define TBD_RATE 48000
#define TBD_FRAME 960 /* samples of one channel */
#define TBD_SLOTS 256 /* voices at once: slot is less */

/* flags */
#define TBD_FRESH 1   /* the slot is somebody new: forget what you had for it */
#define TBD_RESUMED 2 /* frames are missing since the last: they had been silent */

typedef struct {
	float in[TBD_FRAME];      /* the voice, -1 to 1 */
	float out[2 * TBD_FRAME]; /* left, right, left, …: write the voice here; the mix is changed here */
	float path[16];           /* Path.Params of this voice */
	union { /* what AudioReport of main.wasm is to return */
		float report[256];
		unsigned char report_bytes[1024];
	};
	/* What main.wasm last gave SetAudioParams: room for a hundred people with
	 * several radios each. A number in path can say where in it a voice's are. */
	union {
		float params[16384];
		unsigned char param_bytes[65536];
	};
} tbd_block;

static __attribute__((aligned(16))) tbd_block tbd;

#define TBD_VOICE __attribute__((export_name("tbd_audio_voice")))
#define TBD_MIX __attribute__((export_name("tbd_audio_mix")))

int tbd_open(void);

/* Called by code TBDSpeak adds, to stop what runs too long. */
__attribute__((import_module("tbd"), import_name("yield"))) void tbd_yield(void);

__attribute__((export_name("tbd_audio_open"))) int tbd_audio_open(int rate, int frame) {
	tbd_yield(); /* so that the linker keeps it */
	if (rate != TBD_RATE || frame != TBD_FRAME || !tbd_open())
		return 0;
	return (int)(unsigned long)&tbd;
}

#ifdef __cplusplus
}
#endif

#endif
