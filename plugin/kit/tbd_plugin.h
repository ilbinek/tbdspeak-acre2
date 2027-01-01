/* Copyright (c) 2026 ilbinek. SPDX-License-Identifier: MIT */
/* The C side of TBDSpeak's plugin API: for main.wasm, the module with a plugin's
 * logic, in C99 or C++. (tbd_audio.h is for audio.wasm, the one that processes
 * samples.) The example is echo-c. The API this is for is TBD_API, and "api" in
 * plugin.json has to say the same.
 *
 * One source file defines TBD_PLUGIN_IMPLEMENTATION before it includes this; the
 * others just include it. The plugin has one function, which gets everything that
 * happens, one thing at a time:
 *
 *	#define TBD_PLUGIN_IMPLEMENTATION
 *	#include "tbd_plugin.h"
 *
 *	void tbd_on_event(const tbd_event *e) {
 *		if (e->kind == TBD_START)
 *			tbd_log(TBD_INFO, "hello, in time zone %d", (int)e->start.zone);
 *	}
 *
 * It has to return within a second. There are no threads. It is built with a clang
 * for WebAssembly and its C library, both of which are in the WASI SDK
 * (https://github.com/WebAssembly/wasi-sdk). `tbdplugin build` does it, or:
 *
 *	$WASI_SDK/bin/clang   --target=wasm32-wasip1 -mexec-model=reactor -O2 -o main.wasm *.c
 *	$WASI_SDK/bin/clang++ --target=wasm32-wasip1 -mexec-model=reactor -O2 -fno-exceptions -o main.wasm *.cpp
 *
 * "reactor" is a library that stays: constructors of static objects run once,
 * before the first event, and main() is not called. printf goes to the plugin's
 * log. Files, sockets and arguments there are none.
 *
 * Memory: a tbd_text or tbd_json points into the event and is good until
 * tbd_on_event returns. What the header allocates is the buffer for events, one
 * tbd_out of its own, and every tbd_out of the plugin's; they grow with realloc to
 * what they need and stay. Nothing else is allocated.
 *
 * Functions with a result of int32_t return TBD_OK or one of the negative codes,
 * unless they say something else. TBD_NOT_ALLOWED is plugin.json not asking for
 * the permission in brackets.
 *
 * Built for anything but WebAssembly, for a plugin's own tests, the functions of
 * TBDSpeak (tbd_host_…) are left for the tests to define.
 */
#ifndef TBD_PLUGIN_H
#define TBD_PLUGIN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TBD_API "0.9"

/* What functions return. */
enum {
	TBD_OK = 0,
	TBD_MISSING = -1,      /* no such key, file or sound */
	TBD_TOO_LARGE = -2,    /* over a limit */
	TBD_BAD_ARGUMENT = -3, /* a value that makes no sense */
	TBD_NOT_ALLOWED = -4,  /* plugin.json does not ask for the permission */
	TBD_BUSY = -5,         /* something else has it */
	TBD_OFFLINE = -6,      /* no server, or no such connection */
	TBD_TOO_MANY = -7,     /* faster than they are taken */
	TBD_NOT_ASKED = -8,    /* only right after the player has used a control */
	TBD_NOT_LISTED = -9    /* the host is not in "connect" */
};

/* ---- text and JSON ---- */

/* Text in UTF-8, not ended by a zero: printf("%.*s", TBD_STR(t)). */
typedef struct tbd_text {
	const char *p;
	uint32_t n;
} tbd_text;

#define TBD_STR(t) (int)(t).n, (t).p

int tbd_text_is(tbd_text t, const char *s);

/* A value in JSON as it is written, a text with its quotes: tbd_json_string takes
 * it out of them. n is 0 for one that is not there. */
typedef struct tbd_json {
	const char *p;
	uint32_t n;
} tbd_json;

/* A member of an object; nothing for anything else. */
tbd_json tbd_json_get(tbd_json object, const char *name);
/* What an array holds, or an object, to go through with the two after it:
 *	tbd_json list = tbd_json_items(v), item;
 *	while (tbd_json_next(&list, &item)) … */
tbd_json tbd_json_items(tbd_json v);
int tbd_json_next(tbd_json *list, tbd_json *item);
int tbd_json_next_member(tbd_json *list, tbd_json *name, tbd_json *value);
/* The value, or def when it is another kind or not there. */
int tbd_json_bool(tbd_json v, int def);
double tbd_json_number(tbd_json v, double def);
uint64_t tbd_json_id(tbd_json v, uint64_t def); /* a whole number, exactly */
/* A text into buf, ended by a zero and cut short, between two characters, if it
 * does not fit. Returns its length there; "" for what is no text. */
uint32_t tbd_json_string(tbd_json v, char *buf, uint32_t size);

/* A text being put together, for tbd_ui_set and whatever else needs one. All zero
 * is an empty one. When memory runs out, failed is set and p is what fitted. */
typedef struct tbd_out {
	char *p;
	uint32_t n, room;
	int failed;
	int comma; /* the header's */
} tbd_out;

void tbd_out_clear(tbd_out *o); /* empty, and keeps the memory */
void tbd_out_free(tbd_out *o);
void tbd_out_add(tbd_out *o, const void *p, uint32_t n); /* as it is */
void tbd_out_text(tbd_out *o, const char *s);            /* as it is, up to its zero */
void tbd_out_string(tbd_out *o, const char *s);          /* in quotes, as JSON */
void tbd_out_number(tbd_out *o, double v);               /* as JSON; 0 for what is no number */

/* ---- events ---- */

enum tbd_kind {
	TBD_START = 1,         /* start: the first */
	TBD_STOP = 2,          /* the last, with a second to save things */
	TBD_TIMER = 3,         /* timer: see tbd_timer_set */
	TBD_NET_OPEN = 4,      /* net: a connection; net.name is the listener, empty for one from tbd_dial */
	TBD_NET_MESSAGE = 5,   /* message */
	TBD_NET_CLOSED = 6,    /* net: one is gone, or could not be made; net.name is why, if there is something to say */
	TBD_SERVER = 7,        /* server [session.read]: after the start, and on every change */
	TBD_PEOPLE = 8,        /* people [session.read] */
	TBD_TALKING = 9,       /* talking [session.read]: somebody begins or ceases to be heard, the player too */
	TBD_SETTINGS = 10,     /* json: the plugin's settings, an object: after the start, and on every change */
	TBD_PEER = 11,         /* peer [peers]: the same plugin of somebody in the channel */
	TBD_PEER_EVENT = 12,   /* peer [peers]: what it has sent with tbd_peers_event */
	TBD_UI_ACTION = 13,    /* action: the player has used a control */
	TBD_SHOWN = 14,        /* shown: a surface has come into view or gone out of it */
	TBD_LANGUAGE = 15,     /* text: the interface's, "cs" */
	TBD_KEY = 16,          /* key [keys] */
	TBD_CHAT = 17,         /* chat [chat]: a message in the player's channel */
	TBD_GAME_FOLDERS = 18, /* json [game_files]: GameFiles in package abi */
	TBD_LISTEN = 19,       /* listen: how a listener is doing */
	TBD_HTTP_ASK = 20,     /* http: a request to a listener, to be answered with tbd_http_reply */
	TBD_FETCHED = 21,      /* http: the answer to tbd_http_fetch */
	TBD_MICROPHONE = 22,   /* mic [mic]: after the start, and on every change */
	TBD_DATA_CHANGED = 23, /* data [game_data]: a file in "read", at first and whenever it was written */
	TBD_DATA_FOLDER = 24   /* folder [game_data]: how the game's folder is doing */
};

/* The server's id for a person or a channel lasts as long as the connection, or
 * the channel. What lasts longer is a person's uid, and a server's fingerprint. */
typedef struct tbd_server {
	int connected;
	uint32_t connection; /* goes up with every connection: forget the people of the last */
	uint32_t self;       /* the player among the people */
	tbd_json uid, name, fingerprint; /* the player's identity, the server's name and certificate */
	tbd_json channels; /* for tbd_next_channel */
	double speak_range_scale, direct_level_trim; /* the server's rules for speech, 0 for none */
} tbd_server;

/* Longer than any name there is, with its zero. */
#define TBD_NAME_SIZE 260

typedef struct tbd_channel {
	uint64_t id;
	uint64_t parent; /* 0 for none */
	int heading;     /* a line in the list that nobody can be in */
	int password;    /* it needs one */
	char name[TBD_NAME_SIZE];
} tbd_channel;

typedef struct tbd_person {
	uint32_t id;
	uint64_t channel;
	double volume; /* as the player has set them, 1 as they are; TBDSpeak sees to it */
	int muted;     /* by the player, or a plugin for them; the same */
	char name[TBD_NAME_SIZE], uid[TBD_NAME_SIZE];
} tbd_person;

typedef struct tbd_people {
	int all;       /* set is everybody: whoever is not in it has gone */
	tbd_json set;  /* for tbd_next_person: new, or something about them is */
	tbd_json gone; /* for tbd_next_id */
} tbd_people;

/* Each takes the next one off its list; 0 at the end. For a second time through,
 * copy the list first. */
int tbd_next_channel(tbd_json *list, tbd_channel *c);
int tbd_next_person(tbd_json *list, tbd_person *p);
int tbd_next_id(tbd_json *list, uint32_t *id);

/* What has the microphone open. */
enum tbd_mic_by {
	TBD_MIC_NOBODY = 0,
	TBD_MIC_VOICE = 1,       /* voice activation */
	TBD_MIC_KEY = 2,         /* the player's push-to-talk key */
	TBD_MIC_PLUGIN = 3,      /* tbd_mic_set */
	TBD_MIC_ANNOUNCEMENT = 4 /* the key for speaking to the whole server */
};

/* A file of a game's. */
enum tbd_data_state {
	TBD_DATA_GONE = 0,
	TBD_DATA_PRESENT = 1,
	TBD_DATA_TOO_LARGE = 2,  /* more than 1 MB */
	TBD_DATA_UNREADABLE = 3  /* a link, a folder, or the system does not let it be read */
};

enum tbd_folder_state {
	TBD_FOLDER_SEARCHING = 0, /* not found so far; it goes on by itself */
	TBD_FOLDER_READY = 1,
	TBD_FOLDER_TAKEN = 2,  /* another TBDSpeak on this computer answers the game */
	TBD_FOLDER_FAILING = 3 /* found, and files cannot be written there */
};

typedef struct tbd_event {
	enum tbd_kind kind;
	/* The one below that belongs to the kind is filled in, the others are zero. */
	struct {
		tbd_json api, app, lang, version; /* app is TBDSpeak's version, version the plugin's */
		int dev;                          /* out of a developer's folder */
		int32_t zone;                     /* the computer's clock, seconds east of UTC */
	} start;
	struct {
		uint32_t id;
		int64_t now; /* as tbd_now */
	} timer;
	struct {
		uint32_t conn;
		tbd_text name;
	} net;
	struct {
		uint32_t conn;
		int binary; /* always, from a pipe */
		int64_t at; /* when it arrived, which can be a moment before now */
		const unsigned char *p;
		uint32_t n;
	} message;
	tbd_server server;
	tbd_people people;
	struct {
		uint32_t id;
		int on;
	} talking;
	struct {
		uint32_t id;
		int running; /* TBD_PEER: 0 when they no longer run it, or have left */
		const unsigned char *p;
		uint32_t n;
	} peer;
	struct {
		uint32_t surface;
		tbd_json id, value; /* value is true or false, a number or a text by the control's kind */
	} action;
	struct {
		uint32_t surface;
		int on;
	} shown;
	struct {
		tbd_text name;
		int down;
	} key;
	struct {
		uint32_t from;
		int own;
		tbd_json name, text;
	} chat;
	struct {
		tbd_json name;
		int port;
		tbd_json pipe;
		int waiting;    /* for the game: on Linux a pipe is made in the game's Wine */
		tbd_json error; /* why nothing can connect; n is 0 while it can */
		tbd_json help;  /* what the player can do about it, in their language */
	} listen;
	struct {
		uint32_t id;
		/* TBD_HTTP_ASK */
		tbd_json listener, method, path, query;
		/* TBD_FETCHED: status is 0 and error says why when there is no answer */
		int status;
		tbd_json error;
		/* both; headers is an object, by names like "Content-Type" */
		tbd_json headers;
		const unsigned char *body;
		uint32_t n;
		int64_t at;
	} http;
	struct {
		int push_to_talk; /* how the player has chosen to speak; else by voice */
		int sending;      /* they are being heard, by whoever is to hear them */
		enum tbd_mic_by by; /* what has the microphone open; it can be, and nothing sent */
		int key;            /* the player holds their push-to-talk key */
		int muted;          /* the player has muted themselves */
	} mic;
	struct {
		tbd_text name;
		enum tbd_data_state state;
		int64_t at; /* when it was written, as tbd_now */
		/* What is in it. The game can be in the middle of writing it: what makes no
		 * sense yet comes again, and tbd_data_read asks for it. */
		const unsigned char *p;
		uint32_t n;
	} data;
	struct {
		enum tbd_folder_state state;
		int chosen; /* by the player */
	} folder;
	tbd_text text; /* TBD_LANGUAGE */
	tbd_json json; /* TBD_SETTINGS, TBD_GAME_FOLDERS, and the whole of all others in JSON */
} tbd_event;

/* The plugin's. */
void tbd_on_event(const tbd_event *e);

/* ---- log, time, store, files ---- */

enum { TBD_DEBUG = 0, TBD_INFO = 1, TBD_WARN = 2, TBD_ERROR = 3 };

/* As printf; a line longer than 4 KB is cut short. */
#ifdef __clang__
__attribute__((format(printf, 2, 3)))
#endif
void tbd_log(uint32_t level, const char *format, ...);

int64_t tbd_now(void); /* nanoseconds since 1970, UTC */

/* TBD_TIMER every ms, at least 10, until it is set to 0. Up to 32, by ids of the
 * plugin's choice. Ones missed because the plugin was busy are not made up for. */
int32_t tbd_timer_set(uint32_t id, uint32_t ms);

/* What the plugin keeps across restarts: 1 MB together, keys up to 128 bytes. get
 * returns the size, or TBD_MISSING; with less room than that buf is not touched. */
int32_t tbd_store_get(const char *key, void *buf, uint32_t room);
int32_t tbd_store_set(const char *key, const void *value, uint32_t n);
int32_t tbd_store_delete(const char *key);

/* A file of the package, "assets/table.bin". As tbd_store_get. */
int32_t tbd_file_get(const char *name, void *buf, uint32_t room);

/* ---- connections: to the listeners in plugin.json [net.listen], and the plugin's
 * own [net.connect] ---- */

/* They do not wait. TBD_OFFLINE is a connection that is gone; one that does not
 * keep up is closed. A message has up to 1 MB, on a pipe 64 KB. On a pipe both are
 * the same, and exactly n bytes: a zero at the end is only there if it is sent. */
int32_t tbd_send(uint32_t conn, const void *p, uint32_t n);
int32_t tbd_send_text(uint32_t conn, const char *p, uint32_t n);
int32_t tbd_close(uint32_t conn); /* once all that was sent is out */

/* A WebSocket to one of the hosts in "connect", wss://…: the connection's number,
 * or a negative code. TBD_NET_OPEN or TBD_NET_CLOSED follows. */
int32_t tbd_dial(const char *url);

/* Answers a TBD_HTTP_ASK. content_type may be NULL. */
int32_t tbd_http_reply(uint32_t id, int status, const char *content_type, const void *body, uint32_t n);
/* A request to a host in "connect", https://…; TBD_FETCHED has the id. method NULL
 * is GET. headers is a JSON object, or NULL. */
int32_t tbd_http_fetch(uint32_t id, const char *method, const char *url, const char *headers, const void *body, uint32_t n);

/* ---- how everybody sounds [voice] ---- */

/* The effects of a path. */
enum tbd_effect {
	TBD_EFFECT_NONE = 0, /* in the open: left, right, their delays and low_pass */
	TBD_EFFECT_SHORT_WAVE = 1, /* the radios: ear and noise */
	TBD_EFFECT_LONG_RANGE = 2,
	TBD_EFFECT_DIVER = 3,
	TBD_EFFECT_AIRBORNE = 4,
	TBD_EFFECT_INTERCOM = 5,
	TBD_EFFECT_LOUDSPEAKER = 6, /* a radio out loud somewhere: placed like NONE, with noise */
	TBD_EFFECT_CUSTOM = 7       /* the plugin's audio.wasm with params, then placed like NONE [audio.voices] */
};

enum tbd_ear { TBD_EAR_BOTH = 0, TBD_EAR_LEFT = 1, TBD_EAR_RIGHT = 2 };

/* One way a voice reaches the player; a person can have several at once. Begin with
 * tbd_path_init. */
typedef struct tbd_path {
	const char *key; /* its name among the person's: the effect runs on from plan to plan */
	enum tbd_effect effect;
	enum tbd_ear ear;
	double gain;
	double left, right;             /* the ears' own gains */
	double left_delay, right_delay; /* in samples of a 48000th of a second */
	double low_pass;                /* Hz, 0 for none */
	double noise;                   /* 0 clear to 1 garbled */
	float params[16];               /* for CUSTOM: tbd.path in tbd_audio.h */
} tbd_path;

/* A radio being keyed or let go, played once; clicks of one group that sound the
 * same are one. */
typedef struct tbd_click {
	int start, own; /* own is the player's radio, not one they hear */
	enum tbd_ear ear;
	uint16_t group;
	double volume;
	const char *model, *family, *radio; /* the game's name, "airborne", "sw" "lr" "dd"; NULL for none */
} tbd_click;

void tbd_path_init(tbd_path *p, const char *key); /* centred, as loud as it is */

int32_t tbd_voice_take(void); /* TBD_BUSY while something else has the voices */
int32_t tbd_voice_release(void);

/* A plan says how everybody sounds from now on, whole: whoever is not in it is
 * heard as in any channel, and somebody with a path of gain 0 not at all. hearing
 * scales everything, 1 as it is.
 *
 *	tbd_plan_begin(&plan, 1);
 *	tbd_plan_voice(&plan, id);
 *	tbd_plan_path(&plan, &path);     as many as they have, then the next voice
 *	tbd_plan_click(&plan, &click);   all clicks after all voices
 *	tbd_plan_set(&plan);
 */
typedef struct tbd_plan {
	tbd_out out;
	uint32_t voices, paths, clicks, paths_at, clicks_at; /* the header's */
} tbd_plan;

void tbd_plan_begin(tbd_plan *p, double hearing);
void tbd_plan_voice(tbd_plan *p, uint32_t person);
void tbd_plan_path(tbd_plan *p, const tbd_path *x);
void tbd_plan_click(tbd_plan *p, const tbd_click *c);
int32_t tbd_plan_set(tbd_plan *p);

/* ---- the player ---- */

/* Holds the microphone shut, or open as if the player pressed their key; their own
 * mute wins over both, and shut over open. [mic] */
int32_t tbd_mic_set(int shut, int open);
/* The name on the server while the plugin runs; "" gives the player's back. [self.name] */
int32_t tbd_self_name(const char *name);
/* Moves the player; 0 takes them back to where they were before the first time.
 * password may be NULL. [self.channel] */
int32_t tbd_self_channel(uint64_t id, const char *password);
/* Connects to the last server, if there is none. [self.channel] */
int32_t tbd_server_want(void);

/* ---- the same plugin of the others in the channel [peers] ---- */

/* What they are to know of the player, up to 4 KB: whoever comes later has it too.
 * The same again costs nothing. */
int32_t tbd_peers_state(const void *p, uint32_t n);
/* Something once, up to 4 KB: to one of them, or with 0 to all. */
int32_t tbd_peers_event(uint32_t to, const void *p, uint32_t n);

/* Who can be in reach of the player's voice and whose they can be in reach of, for
 * the server not to send everybody's to everybody. It counts for a second: set it
 * with every plan. NULL is everybody. hears and speaks are names of the plugin's
 * own, a frequency say, up to 64 each. */
typedef struct tbd_route {
	double pos[3], radius;
	const char *const *hears, *const *speaks;
	uint32_t hears_count, speaks_count;
} tbd_route;
int32_t tbd_route_set(const tbd_route *r);

/* ---- other people ---- */

int32_t tbd_chat_send(const char *text);                /* [chat] */
int32_t tbd_person_mute(uint32_t id, int on);           /* for the player only [moderate] */
int32_t tbd_person_move(uint32_t id, uint64_t channel); /* as far as their rights go [moderate] */

/* ---- sounds of the plugin's own [sound] ---- */

/* Begin with tbd_sound_init. */
typedef struct tbd_sound {
	const char *file; /* "assets/beep.ogg", or a name from tbd_sound_load */
	double gain;      /* 0 to 1, the file as it is */
	enum tbd_ear ear;
	int placed; /* by these instead of ear; the gains are 0 to 1, the delays as in tbd_path */
	double left, right, left_delay, right_delay;
	int loop; /* until it is stopped */
} tbd_sound;

void tbd_sound_init(tbd_sound *s, const char *file);
int32_t tbd_sound_play(const tbd_sound *s);             /* its id, above 0, or a negative code; up to 16 */
int32_t tbd_sound_move(uint32_t id, const tbd_sound *s); /* elsewhere, or as loud as this, from now on */
int32_t tbd_sound_stop(uint32_t id);                    /* 0 is all of them */
/* A whole WAV, OGG or MP3 file, up to 4 MB and a minute, to be played by a name
 * that does not begin with "assets/"; the same name again replaces it, and no bytes
 * forget it. What is playing plays on. Up to 64; with the assets five minutes. */
int32_t tbd_sound_load(const char *name, const void *p, uint32_t n);

/* ---- audio.wasm ---- */

/* What it finds in tbd.params from its next frame on: up to 64 KB, zero after n. */
int32_t tbd_audio_params(const void *p, uint32_t n);
/* What it last left in tbd.report, up to 1 KB. Returns 1024. */
int32_t tbd_audio_report(void *buf, uint32_t room);

/* ---- what the plugin shows ---- */

/* The surfaces. */
enum {
	TBD_UI_SETTINGS = 1, /* its page in Settings, Plugins */
	TBD_UI_WINDOW = 2,   /* its window; "window" in plugin.json is the title */
	TBD_UI_STATUS = 3    /* one line in the main window: tbd_status */
};

enum tbd_value { TBD_NO_VALUE = 0, TBD_BOOL = 1, TBD_NUMBER = 2, TBD_TEXT = 3 };

typedef struct tbd_option {
	const char *id, *label;
} tbd_option;

typedef struct tbd_cell {
	const char *text, *level;
} tbd_cell;

/* One thing on a page; what is NULL or 0 is left out, so begin with all zero.
 * Node in package abi says what each kind uses. */
typedef struct tbd_node {
	/* "heading" "text" "keyvalue" "badge" "progress" "group" "table",
	 * "switch" "slider" "number" "choice" "input" "button" */
	const char *kind;
	const char *id;      /* a control's, for TBD_UI_ACTION; or */
	const char *setting; /* the setting it changes, for TBD_SETTINGS */
	const char *label, *text, *note, *unit;
	const char *level; /* "ok" "warn" "bad" */
	const char *style; /* a button's: "primary" "danger" */
	int mono, disabled, side_by_side;
	enum tbd_value value_kind;
	double number; /* the value of TBD_NUMBER, and of TBD_BOOL */
	const char *string;
	double min, max, step;
	const tbd_option *options;
	uint32_t option_count;
	const char *const *columns; /* a table's titles */
	uint32_t column_count;
	const tbd_cell *cells; /* its rows one after the other */
	uint32_t row_count;
} tbd_node;

/* Puts a page together. A group is filled by what comes between tbd_ui_group and
 * tbd_ui_end. */
void tbd_ui_begin(tbd_out *o);
void tbd_ui_add(tbd_out *o, const tbd_node *n);
void tbd_ui_group(tbd_out *o, const tbd_node *n); /* n->kind is "group" */
void tbd_ui_end(tbd_out *o);
int32_t tbd_ui_set(uint32_t surface, tbd_out *o); /* no need to while it is not TBD_SHOWN */

int32_t tbd_status(const char *text, const char *level); /* "" for none; level may be NULL */
int32_t tbd_notice(uint32_t level, const char *text);    /* a word to the player, TBD_INFO to TBD_ERROR */

/* ---- a game's files [game_files] ---- */

enum {
	TBD_FILES_SCAN = 1,      /* look for the folders again */
	TBD_FILES_BROWSE = 2,    /* have the player choose one */
	TBD_FILES_INSTALL = 3,   /* put the plugin's files into a folder */
	TBD_FILES_RESTORE = 4,   /* and back what was there */
	TBD_FILES_CONFIGURE = 5, /* tell the game's side the port again */
	TBD_FILES_FORGET = 6     /* no longer list the folder */
};

/* On a folder's id in TBD_GAME_FOLDERS, or NULL. All but SCAN are for a button. */
int32_t tbd_game_files(uint32_t what, const char *folder);

/* ---- files a game exchanges [game_data] ---- */

/* Writes a file in plugin.json's "game_data", whole: the game never sees half of
 * it. The last one counts; before there is a folder it is kept. One that is also
 * read is not written if the game has written it since it last came. */
int32_t tbd_data_write(const char *name, const void *p, uint32_t n);
/* Has one sent again, changed or not. */
int32_t tbd_data_read(const char *name);

enum { TBD_FOLDER_LOOK = 1, TBD_FOLDER_CHOOSE = 2, TBD_FOLDER_FORGET = 3 };
/* Looks for the folder now; has the player choose it; goes back to the usual one.
 * The last two are for a button. */
int32_t tbd_data_folder(uint32_t what);

/* ---- TBDSpeak's functions as they are ---- */

#ifdef __wasm__
#define TBD_IMPORT(name) __attribute__((import_module("tbd"), import_name(#name)))
#define TBD_EXPORT(name) __attribute__((export_name(#name)))
#else
#define TBD_IMPORT(name)
#define TBD_EXPORT(name)
#endif

TBD_IMPORT(yield) void tbd_host_yield(void);
TBD_IMPORT(log) void tbd_host_log(uint32_t level, const void *p, uint32_t n);
TBD_IMPORT(now) int64_t tbd_host_now(void);
TBD_IMPORT(timer_set) int32_t tbd_host_timer_set(uint32_t id, uint32_t ms);
TBD_IMPORT(store_get) int32_t tbd_host_store_get(const void *key, uint32_t key_n, void *p, uint32_t n);
TBD_IMPORT(store_set) int32_t tbd_host_store_set(const void *key, uint32_t key_n, const void *p, uint32_t n);
TBD_IMPORT(store_delete) int32_t tbd_host_store_delete(const void *key, uint32_t key_n);
TBD_IMPORT(net_send) int32_t tbd_host_net_send(uint32_t conn, uint32_t kind, const void *p, uint32_t n);
TBD_IMPORT(net_close) int32_t tbd_host_net_close(uint32_t conn);
TBD_IMPORT(net_dial) int32_t tbd_host_net_dial(const void *p, uint32_t n);
TBD_IMPORT(http_reply) int32_t tbd_host_http_reply(const void *p, uint32_t n);
TBD_IMPORT(http_fetch) int32_t tbd_host_http_fetch(const void *p, uint32_t n);
TBD_IMPORT(voice_take) int32_t tbd_host_voice_take(void);
TBD_IMPORT(voice_release) int32_t tbd_host_voice_release(void);
TBD_IMPORT(voice_set) int32_t tbd_host_voice_set(const void *p, uint32_t n);
TBD_IMPORT(mic_set) int32_t tbd_host_mic_set(uint32_t gates);
TBD_IMPORT(self_name) int32_t tbd_host_self_name(const void *p, uint32_t n);
TBD_IMPORT(self_channel) int32_t tbd_host_self_channel(uint64_t id, const void *p, uint32_t n);
TBD_IMPORT(server_want) int32_t tbd_host_server_want(void);
TBD_IMPORT(peers_state) int32_t tbd_host_peers_state(const void *p, uint32_t n);
TBD_IMPORT(peers_event) int32_t tbd_host_peers_event(uint32_t to, const void *p, uint32_t n);
TBD_IMPORT(route_set) int32_t tbd_host_route_set(const void *p, uint32_t n);
TBD_IMPORT(file_get) int32_t tbd_host_file_get(const void *name, uint32_t name_n, void *p, uint32_t n);
TBD_IMPORT(ui_set) int32_t tbd_host_ui_set(uint32_t surface, const void *p, uint32_t n);
TBD_IMPORT(ui_notice) int32_t tbd_host_ui_notice(uint32_t level, const void *p, uint32_t n);
TBD_IMPORT(chat_send) int32_t tbd_host_chat_send(const void *p, uint32_t n);
TBD_IMPORT(person_mute) int32_t tbd_host_person_mute(uint32_t id, uint32_t on);
TBD_IMPORT(person_move) int32_t tbd_host_person_move(uint32_t id, uint64_t channel);
TBD_IMPORT(game_files) int32_t tbd_host_game_files(uint32_t what, const void *p, uint32_t n);
TBD_IMPORT(data_write) int32_t tbd_host_data_write(const void *name, uint32_t name_n, const void *p, uint32_t n);
TBD_IMPORT(data_read) int32_t tbd_host_data_read(const void *name, uint32_t name_n);
TBD_IMPORT(data_folder) int32_t tbd_host_data_folder(uint32_t what);
TBD_IMPORT(sound_play) int32_t tbd_host_sound_play(const void *p, uint32_t n);
TBD_IMPORT(sound_move) int32_t tbd_host_sound_move(uint32_t id, const void *p, uint32_t n);
TBD_IMPORT(sound_stop) int32_t tbd_host_sound_stop(uint32_t id);
TBD_IMPORT(sound_load) int32_t tbd_host_sound_load(const void *name, uint32_t name_n, const void *p, uint32_t n);
TBD_IMPORT(audio_params) int32_t tbd_host_audio_params(const void *p, uint32_t n);
TBD_IMPORT(audio_report) int32_t tbd_host_audio_report(void *p, uint32_t n);

/* The module's side: TBDSpeak calls these, and so can a test, to hand over events. */
void *tbd_buffer(uint32_t size);
void tbd_handle(const void *p, uint32_t n);

#ifdef __cplusplus
}
#endif

#endif /* TBD_PLUGIN_H */

/* ======== */

#if defined(TBD_PLUGIN_IMPLEMENTATION) && !defined(TBD_PLUGIN_IMPLEMENTED)
#define TBD_PLUGIN_IMPLEMENTED

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

static tbd_out tbd__scratch;

static uint32_t tbd__len(const char *s) { return s ? (uint32_t)strlen(s) : 0; }

/* ---- reading JSON ----
 *
 * What TBDSpeak sends is well formed; what is not is still never read past its end. */

int tbd_text_is(tbd_text t, const char *s) { return tbd__len(s) == t.n && memcmp(t.p, s, t.n) == 0; }

static tbd_json tbd__trim(const char *p, const char *end) {
	tbd_json v;
	while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t' || *p == ','))
		p++;
	v.p = p;
	v.n = (uint32_t)(end - p);
	return v;
}

/* The size of the value v begins with. */
static uint32_t tbd__value(tbd_json v) {
	uint32_t i = 0, depth = 0;
	int quoted = 0;
	for (; i < v.n; i++) {
		char c = v.p[i];
		if (quoted) {
			if (c == '\\')
				i++;
			else if (c == '"' && !(quoted = 0) && depth == 0)
				return i + 1;
			continue;
		}
		if (c == '"') {
			quoted = 1;
		} else if (c == '{' || c == '[') {
			depth++;
		} else if (c == '}' || c == ']') {
			if (depth == 0)
				return i;
			if (--depth == 0)
				return i + 1;
		} else if (depth == 0 && (c == ',' || c == ':' || c == ' ' || c == '\n' || c == '\r' || c == '\t')) {
			return i;
		}
	}
	return i < v.n ? i : v.n;
}

tbd_json tbd_json_items(tbd_json v) {
	tbd_json none = {0, 0};
	if (v.n < 2 || (v.p[0] != '[' && v.p[0] != '{'))
		return none;
	return tbd__trim(v.p + 1, v.p + v.n - 1);
}

int tbd_json_next(tbd_json *list, tbd_json *item) {
	const char *end = list->p + list->n;
	uint32_t n = tbd__value(*list);
	if (n == 0)
		return 0;
	item->p = list->p;
	item->n = n;
	*list = tbd__trim(list->p + n, end);
	return 1;
}

int tbd_json_next_member(tbd_json *list, tbd_json *name, tbd_json *value) {
	const char *end = list->p + list->n;
	if (!tbd_json_next(list, name) || list->n == 0 || *list->p != ':')
		return 0;
	*list = tbd__trim(list->p + 1, end);
	return tbd_json_next(list, value);
}

static uint32_t tbd__hex4(const char *p, const char *end) {
	uint32_t v = 0;
	int i;
	if (end - p < 4)
		return 0xFFFD;
	for (i = 0; i < 4; i++) {
		char c = p[i];
		v = v << 4 | (uint32_t)(c >= 'a' ? c - 'a' + 10 : c >= 'A' ? c - 'A' + 10 : c - '0');
	}
	return v & 0xFFFF;
}

/* The next character of a text, in UTF-8; its size, 0 at the end. */
static int tbd__char(const char **at, const char *end, char out[4]) {
	const char *p = *at;
	uint32_t c;
	if (p >= end)
		return 0;
	if (*p != '\\') {
		unsigned char first = (unsigned char)*p;
		int n = first < 0xC0 ? 1 : first < 0xE0 ? 2 : first < 0xF0 ? 3 : 4, i;
		if (n > end - p)
			n = 1;
		for (i = 0; i < n; i++)
			out[i] = p[i];
		*at = p + n;
		return n;
	}
	if (++p >= end)
		return 0;
	*at = p + 1;
	switch (*p) {
	case 'n': out[0] = '\n'; return 1;
	case 't': out[0] = '\t'; return 1;
	case 'r': out[0] = '\r'; return 1;
	case 'b': out[0] = '\b'; return 1;
	case 'f': out[0] = '\f'; return 1;
	case 'u': break;
	default: out[0] = *p; return 1;
	}
	c = tbd__hex4(p + 1, end);
	p = end - p > 5 ? p + 5 : end;
	if (c >= 0xD800 && c < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
		c = 0x10000 + ((c - 0xD800) << 10) + ((tbd__hex4(p + 2, end) - 0xDC00) & 0x3FF);
		p += 6;
	}
	*at = p;
	if (c < 0x80) {
		out[0] = (char)c;
		return 1;
	}
	if (c < 0x800) {
		out[0] = (char)(0xC0 | c >> 6);
		out[1] = (char)(0x80 | (c & 0x3F));
		return 2;
	}
	if (c < 0x10000) {
		out[0] = (char)(0xE0 | c >> 12);
		out[1] = (char)(0x80 | (c >> 6 & 0x3F));
		out[2] = (char)(0x80 | (c & 0x3F));
		return 3;
	}
	out[0] = (char)(0xF0 | c >> 18);
	out[1] = (char)(0x80 | (c >> 12 & 0x3F));
	out[2] = (char)(0x80 | (c >> 6 & 0x3F));
	out[3] = (char)(0x80 | (c & 0x3F));
	return 4;
}

uint32_t tbd_json_string(tbd_json v, char *buf, uint32_t size) {
	uint32_t used = 0;
	char c[4];
	int n;
	const char *p = v.p, *end = v.p + v.n;
	if (size == 0)
		return 0;
	if (v.n >= 2 && *p == '"') {
		for (p++, end--; (n = tbd__char(&p, end, c)) > 0 && used + (uint32_t)n < size; used += (uint32_t)n)
			memcpy(buf + used, c, (size_t)n);
	}
	buf[used] = 0;
	return used;
}

tbd_json tbd_json_get(tbd_json object, const char *name) {
	tbd_json none = {0, 0}, list, key, value;
	if (object.n == 0 || object.p[0] != '{')
		return none;
	list = tbd_json_items(object);
	while (tbd_json_next_member(&list, &key, &value)) {
		const char *p = key.p + 1, *end = key.p + key.n - 1, *want = name;
		char c[4];
		int n = 0;
		while (key.n >= 2 && (n = tbd__char(&p, end, c)) > 0) {
			if (strncmp(want, c, (size_t)n) != 0)
				break;
			want += n;
		}
		if (n == 0 && *want == 0)
			return value;
	}
	return none;
}

int tbd_json_bool(tbd_json v, int def) {
	if (v.n == 4 && memcmp(v.p, "true", 4) == 0)
		return 1;
	if (v.n == 5 && memcmp(v.p, "false", 5) == 0)
		return 0;
	return def;
}

static int tbd__digits(tbd_json v, char buf[40]) {
	uint32_t n = v.n < 39 ? v.n : 39;
	if (n == 0 || (v.p[0] != '-' && (v.p[0] < '0' || v.p[0] > '9')))
		return 0;
	memcpy(buf, v.p, n);
	buf[n] = 0;
	return 1;
}

double tbd_json_number(tbd_json v, double def) {
	char buf[40];
	return tbd__digits(v, buf) ? strtod(buf, NULL) : def;
}

uint64_t tbd_json_id(tbd_json v, uint64_t def) {
	char buf[40];
	return tbd__digits(v, buf) ? (uint64_t)strtoull(buf, NULL, 10) : def;
}

/* ---- writing ---- */

void tbd_out_clear(tbd_out *o) {
	o->n = 0;
	o->failed = o->comma = 0;
}

void tbd_out_free(tbd_out *o) {
	free(o->p);
	memset(o, 0, sizeof *o);
}

void tbd_out_add(tbd_out *o, const void *p, uint32_t n) {
	if (o->failed)
		return;
	if (n > o->room - o->n) {
		uint32_t room = o->room ? o->room : 1024;
		char *q;
		while (room - o->n < n) {
			if (room > 0x20000000) {
				o->failed = 1;
				return;
			}
			room *= 2;
		}
		q = (char *)realloc(o->p, room);
		if (!q) {
			o->failed = 1;
			return;
		}
		o->p = q;
		o->room = room;
	}
	if (n)
		memcpy(o->p + o->n, p, n);
	o->n += n;
}

void tbd_out_text(tbd_out *o, const char *s) { tbd_out_add(o, s, tbd__len(s)); }

void tbd_out_string(tbd_out *o, const char *s) {
	static const char hex[] = "0123456789abcdef";
	const char *from = s ? s : "";
	tbd_out_add(o, "\"", 1);
	for (s = from; *s; s++) {
		unsigned char c = (unsigned char)*s;
		if (c >= 0x20 && c != '"' && c != '\\')
			continue;
		tbd_out_add(o, from, (uint32_t)(s - from));
		if (c == '"' || c == '\\') {
			tbd_out_add(o, "\\", 1);
			tbd_out_add(o, s, 1);
		} else {
			char esc[6] = {'\\', 'u', '0', '0', 0, 0};
			esc[4] = hex[c >> 4];
			esc[5] = hex[c & 15];
			tbd_out_add(o, esc, 6);
		}
		from = s + 1;
	}
	tbd_out_add(o, from, (uint32_t)(s - from));
	tbd_out_add(o, "\"", 1);
}

void tbd_out_number(tbd_out *o, double v) {
	char buf[40];
	if (!(v > -1e300 && v < 1e300))
		v = 0;
	snprintf(buf, sizeof buf, "%.15g", v);
	tbd_out_text(o, buf);
}

static void tbd__u16(tbd_out *o, uint32_t v) {
	unsigned char b[2];
	b[0] = (unsigned char)v;
	b[1] = (unsigned char)(v >> 8);
	tbd_out_add(o, b, 2);
}

static void tbd__put32(void *at, uint32_t v) {
	unsigned char *b = (unsigned char *)at;
	b[0] = (unsigned char)v;
	b[1] = (unsigned char)(v >> 8);
	b[2] = (unsigned char)(v >> 16);
	b[3] = (unsigned char)(v >> 24);
}

static void tbd__u32(tbd_out *o, uint32_t v) {
	unsigned char b[4];
	tbd__put32(b, v);
	tbd_out_add(o, b, 4);
}

static void tbd__f64(tbd_out *o, double v) {
	uint64_t bits;
	memcpy(&bits, &v, 8);
	tbd__u32(o, (uint32_t)bits);
	tbd__u32(o, (uint32_t)(bits >> 32));
}

static void tbd__name(tbd_out *o, const char *s) {
	uint32_t n = tbd__len(s);
	n = n < 256 ? n : 256;
	tbd__u16(o, n);
	tbd_out_add(o, s, n);
}

/* ---- events ---- */

static uint32_t tbd__get32(const unsigned char *p) {
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int64_t tbd__get64(const unsigned char *p) { return (int64_t)((uint64_t)tbd__get32(p) | (uint64_t)tbd__get32(p + 4) << 32); }

int tbd_next_channel(tbd_json *list, tbd_channel *c) {
	tbd_json v;
	if (!tbd_json_next(list, &v))
		return 0;
	c->id = tbd_json_id(tbd_json_get(v, "id"), 0);
	c->parent = tbd_json_id(tbd_json_get(v, "parent"), 0);
	c->heading = tbd_json_bool(tbd_json_get(v, "heading"), 0);
	c->password = tbd_json_bool(tbd_json_get(v, "password"), 0);
	tbd_json_string(tbd_json_get(v, "name"), c->name, sizeof c->name);
	return 1;
}

int tbd_next_person(tbd_json *list, tbd_person *p) {
	tbd_json v;
	if (!tbd_json_next(list, &v))
		return 0;
	p->id = (uint32_t)tbd_json_id(tbd_json_get(v, "id"), 0);
	p->channel = tbd_json_id(tbd_json_get(v, "channel"), 0);
	p->volume = tbd_json_number(tbd_json_get(v, "volume"), 1);
	p->muted = tbd_json_bool(tbd_json_get(v, "muted"), 0);
	tbd_json_string(tbd_json_get(v, "name"), p->name, sizeof p->name);
	tbd_json_string(tbd_json_get(v, "uid"), p->uid, sizeof p->uid);
	return 1;
}

int tbd_next_id(tbd_json *list, uint32_t *id) {
	tbd_json v;
	if (!tbd_json_next(list, &v))
		return 0;
	*id = (uint32_t)tbd_json_id(v, 0);
	return 1;
}

static int tbd__is(tbd_json v, const char *s) {
	uint32_t n = tbd__len(s);
	return v.n == n + 2 && memcmp(v.p + 1, s, n) == 0;
}

/* A text that is empty is not there. */
static tbd_json tbd__filled(tbd_json v) {
	if (v.n <= 2)
		v.n = 0;
	return v;
}

static void tbd__event(uint32_t kind, const unsigned char *p, uint32_t n) {
	static tbd_event e; /* not on the stack, which is small in WebAssembly */
	tbd_json v;
	uint32_t first = n >= 4 ? tbd__get32(p) : 0, second = n >= 8 ? tbd__get32(p + 4) : 0;
	uint32_t rest = n >= 8 ? n - 8 : 0;
	const unsigned char *data = n >= 8 ? p + 8 : p + n;
	memset(&e, 0, sizeof e);
	e.kind = (enum tbd_kind)kind;
	e.json.p = v.p = (const char *)p;
	e.json.n = v.n = n;
	switch (kind) {
	case TBD_START:
		e.start.api = tbd_json_get(v, "api");
		e.start.app = tbd_json_get(v, "app");
		e.start.lang = tbd_json_get(v, "lang");
		e.start.version = tbd_json_get(v, "version");
		e.start.dev = tbd_json_bool(tbd_json_get(v, "dev"), 0);
		e.start.zone = (int32_t)tbd_json_number(tbd_json_get(v, "zone"), 0);
		break;
	case TBD_STOP:
	case TBD_SETTINGS:
	case TBD_GAME_FOLDERS:
		break;
	case TBD_TIMER:
		if (n < 16)
			return;
		e.timer.id = first;
		e.timer.now = tbd__get64(p + 8);
		break;
	case TBD_NET_OPEN:
	case TBD_NET_CLOSED:
		e.net.conn = first;
		e.net.name.p = (const char *)data;
		e.net.name.n = rest;
		break;
	case TBD_NET_MESSAGE:
		if (n < 16)
			return;
		e.message.conn = first;
		e.message.binary = second == 2;
		e.message.at = tbd__get64(p + 8);
		e.message.p = p + 16;
		e.message.n = n - 16;
		break;
	case TBD_SERVER:
		e.server.connected = tbd_json_bool(tbd_json_get(v, "connected"), 0);
		e.server.connection = (uint32_t)tbd_json_id(tbd_json_get(v, "connection"), 0);
		e.server.self = (uint32_t)tbd_json_id(tbd_json_get(v, "self"), 0);
		e.server.uid = tbd_json_get(v, "uid");
		e.server.name = tbd_json_get(v, "name");
		e.server.fingerprint = tbd_json_get(v, "fingerprint");
		e.server.channels = tbd_json_items(tbd_json_get(v, "channels"));
		e.server.speak_range_scale = tbd_json_number(tbd_json_get(v, "speakRangeScale"), 0);
		e.server.direct_level_trim = tbd_json_number(tbd_json_get(v, "directLevelTrim"), 0);
		break;
	case TBD_PEOPLE:
		e.people.all = tbd_json_bool(tbd_json_get(v, "all"), 0);
		e.people.set = tbd_json_items(tbd_json_get(v, "set"));
		e.people.gone = tbd_json_items(tbd_json_get(v, "gone"));
		break;
	case TBD_TALKING:
		e.talking.id = first;
		e.talking.on = second != 0;
		break;
	case TBD_PEER:
	case TBD_PEER_EVENT:
		e.peer.id = first;
		e.peer.running = kind == TBD_PEER_EVENT || second != 0;
		e.peer.p = data;
		e.peer.n = rest;
		break;
	case TBD_UI_ACTION:
		e.action.surface = (uint32_t)tbd_json_id(tbd_json_get(v, "surface"), 0);
		e.action.id = tbd_json_get(v, "id");
		e.action.value = tbd_json_get(v, "value");
		break;
	case TBD_SHOWN:
		e.shown.surface = first;
		e.shown.on = second != 0;
		break;
	case TBD_LANGUAGE:
		e.text.p = (const char *)p;
		e.text.n = n;
		break;
	case TBD_KEY:
		e.key.down = first != 0;
		e.key.name.p = (const char *)data;
		e.key.name.n = rest;
		break;
	case TBD_DATA_CHANGED:
		if (n < 16 || n - 16 < p[1])
			return;
		e.data.state = (enum tbd_data_state)p[0];
		e.data.at = tbd__get64(p + 8);
		e.data.name.p = (const char *)p + 16;
		e.data.name.n = p[1];
		e.data.p = p + 16 + p[1];
		e.data.n = n - 16 - p[1];
		break;
	case TBD_DATA_FOLDER: {
		tbd_json state = tbd_json_get(v, "state");
		e.folder.chosen = tbd_json_bool(tbd_json_get(v, "chosen"), 0);
		e.folder.state = tbd__is(state, "ready") ? TBD_FOLDER_READY
			: tbd__is(state, "taken") ? TBD_FOLDER_TAKEN
			: tbd__is(state, "failing") ? TBD_FOLDER_FAILING : TBD_FOLDER_SEARCHING;
		break;
	}
	case TBD_CHAT:
		e.chat.from = (uint32_t)tbd_json_id(tbd_json_get(v, "from"), 0);
		e.chat.own = tbd_json_bool(tbd_json_get(v, "own"), 0);
		e.chat.name = tbd_json_get(v, "name");
		e.chat.text = tbd_json_get(v, "text");
		break;
	case TBD_LISTEN:
		e.listen.name = tbd_json_get(v, "name");
		e.listen.port = (int)tbd_json_number(tbd_json_get(v, "port"), 0);
		e.listen.pipe = tbd_json_get(v, "pipe");
		e.listen.waiting = tbd_json_bool(tbd_json_get(v, "waiting"), 0);
		e.listen.error = tbd__filled(tbd_json_get(v, "err"));
		e.listen.help = tbd__filled(tbd_json_get(v, "help"));
		break;
	case TBD_HTTP_ASK:
	case TBD_FETCHED:
		if (second > rest)
			return;
		v.p = e.json.p = (const char *)data;
		v.n = e.json.n = second;
		e.http.id = first;
		e.http.listener = tbd_json_get(v, "listener");
		e.http.method = tbd_json_get(v, "method");
		e.http.path = tbd_json_get(v, "path");
		e.http.query = tbd_json_get(v, "query");
		e.http.status = (int)tbd_json_number(tbd_json_get(v, "status"), 0);
		e.http.error = tbd__filled(tbd_json_get(v, "err"));
		e.http.headers = tbd_json_get(v, "headers");
		e.http.at = (int64_t)tbd_json_id(tbd_json_get(v, "at"), 0);
		e.http.body = data + second;
		e.http.n = rest - second;
		break;
	case TBD_MICROPHONE: {
		tbd_json by = tbd_json_get(v, "by");
		e.mic.push_to_talk = tbd__is(tbd_json_get(v, "mode"), "key");
		e.mic.sending = tbd_json_bool(tbd_json_get(v, "sending"), 0);
		e.mic.key = tbd_json_bool(tbd_json_get(v, "key"), 0);
		e.mic.muted = tbd_json_bool(tbd_json_get(v, "muted"), 0);
		e.mic.by = tbd__is(by, "voice") ? TBD_MIC_VOICE
			: tbd__is(by, "key") ? TBD_MIC_KEY
			: tbd__is(by, "plugin") ? TBD_MIC_PLUGIN
			: tbd__is(by, "announcement") ? TBD_MIC_ANNOUNCEMENT : TBD_MIC_NOBODY;
		break;
	}
	default:
		return; /* one this header does not know */
	}
	tbd_on_event(&e);
}

TBD_EXPORT(tbd_buffer) void *tbd_buffer(uint32_t size) {
	static void *buffer;
	static uint32_t room;
	if (size > room) {
		void *p = realloc(buffer, size);
		if (!p)
			return (void *)(uintptr_t)0xFFFFFFF0u; /* outside: TBDSpeak ends the plugin */
		buffer = p;
		room = size;
	}
	return buffer;
}

TBD_EXPORT(tbd_handle) void tbd_handle(const void *at, uint32_t n) {
	const unsigned char *p = (const unsigned char *)at;
	tbd_host_yield(); /* TBDSpeak's own code calls it; here, for the linker to keep it */
	while (n >= 8) {
		uint32_t kind = (uint32_t)p[0] | (uint32_t)p[1] << 8, size = tbd__get32(p + 4), step;
		if (size > n - 8)
			return;
		tbd__event(kind, p + 8, size);
		step = 8 + ((size + 7) & ~7u);
		if (step > n)
			return;
		p += step;
		n -= step;
	}
}

/* ---- calls ---- */

void tbd_log(uint32_t level, const char *format, ...) {
	char line[4096];
	va_list args;
	int n;
	va_start(args, format);
	n = vsnprintf(line, sizeof line, format, args);
	va_end(args);
	if (n > 0)
		tbd_host_log(level, line, n < (int)sizeof line ? (uint32_t)n : (uint32_t)sizeof line - 1);
}

int64_t tbd_now(void) { return tbd_host_now(); }
int32_t tbd_timer_set(uint32_t id, uint32_t ms) { return tbd_host_timer_set(id, ms); }

int32_t tbd_store_get(const char *key, void *buf, uint32_t room) { return tbd_host_store_get(key, tbd__len(key), buf, room); }
int32_t tbd_store_set(const char *key, const void *value, uint32_t n) { return tbd_host_store_set(key, tbd__len(key), value, n); }
int32_t tbd_store_delete(const char *key) { return tbd_host_store_delete(key, tbd__len(key)); }
int32_t tbd_file_get(const char *name, void *buf, uint32_t room) { return tbd_host_file_get(name, tbd__len(name), buf, room); }

int32_t tbd_send(uint32_t conn, const void *p, uint32_t n) { return tbd_host_net_send(conn, 2, p, n); }
int32_t tbd_send_text(uint32_t conn, const char *p, uint32_t n) { return tbd_host_net_send(conn, 1, p, n); }
int32_t tbd_close(uint32_t conn) { return tbd_host_net_close(conn); }

/* ,"name": and no comma for the first. */
static void tbd__key(tbd_out *o, const char *name) {
	if (o->comma)
		tbd_out_text(o, ",");
	o->comma = 1;
	tbd_out_string(o, name);
	tbd_out_text(o, ":");
}

static void tbd__member(tbd_out *o, const char *name, const char *s) {
	if (!s)
		return;
	tbd__key(o, name);
	tbd_out_string(o, s);
}

static void tbd__number(tbd_out *o, const char *name, double v) {
	if (v == 0)
		return;
	tbd__key(o, name);
	tbd_out_number(o, v);
}

static void tbd__flag(tbd_out *o, const char *name, int on) {
	if (!on)
		return;
	tbd__key(o, name);
	tbd_out_text(o, "true");
}

static tbd_out *tbd__object(void) {
	tbd_out_clear(&tbd__scratch);
	tbd_out_text(&tbd__scratch, "{");
	return &tbd__scratch;
}

int32_t tbd_dial(const char *url) {
	tbd_out *o = tbd__object();
	tbd__member(o, "url", url);
	tbd_out_text(o, "}");
	return o->failed ? TBD_TOO_LARGE : tbd_host_net_dial(o->p, o->n);
}

/* An HTTP block: the number, the head's size, the head and the body. */
static tbd_out *tbd__http(uint32_t id) {
	tbd_out *o = &tbd__scratch;
	tbd_out_clear(o);
	tbd__u32(o, id);
	tbd__u32(o, 0);
	tbd_out_text(o, "{");
	return o;
}

static int tbd__http_body(tbd_out *o, const void *body, uint32_t n) {
	tbd_out_text(o, "}");
	if (!o->failed)
		tbd__put32(o->p + 4, o->n - 8);
	tbd_out_add(o, body, n);
	return !o->failed;
}

int32_t tbd_http_reply(uint32_t id, int status, const char *content_type, const void *body, uint32_t n) {
	tbd_out *o = tbd__http(id);
	tbd__number(o, "status", status);
	if (content_type) {
		tbd__key(o, "headers");
		tbd_out_text(o, "{\"Content-Type\":");
		tbd_out_string(o, content_type);
		tbd_out_text(o, "}");
	}
	return tbd__http_body(o, body, n) ? tbd_host_http_reply(o->p, o->n) : TBD_TOO_LARGE;
}

int32_t tbd_http_fetch(uint32_t id, const char *method, const char *url, const char *headers, const void *body, uint32_t n) {
	tbd_out *o = tbd__http(id);
	tbd__member(o, "method", method);
	tbd__member(o, "url", url);
	if (headers) {
		tbd__key(o, "headers");
		tbd_out_text(o, headers);
	}
	return tbd__http_body(o, body, n) ? tbd_host_http_fetch(o->p, o->n) : TBD_TOO_LARGE;
}

/* ---- the plan ---- */

void tbd_path_init(tbd_path *p, const char *key) {
	memset(p, 0, sizeof *p);
	p->key = key;
	p->gain = p->left = p->right = 1;
}

int32_t tbd_voice_take(void) { return tbd_host_voice_take(); }
int32_t tbd_voice_release(void) { return tbd_host_voice_release(); }

void tbd_plan_begin(tbd_plan *p, double hearing) {
	tbd_out_clear(&p->out);
	p->voices = p->paths = p->clicks = p->paths_at = p->clicks_at = 0;
	tbd__u32(&p->out, 2);
	tbd__f64(&p->out, hearing);
	tbd__u32(&p->out, 0); /* voices */
}

/* Ends a voice, or the clicks: writes down how many there were. */
static void tbd__plan_count(tbd_plan *p, uint32_t at, uint32_t count) {
	if (at && !p->out.failed)
		tbd__put32(p->out.p + at, count);
}

void tbd_plan_voice(tbd_plan *p, uint32_t person) {
	tbd__plan_count(p, p->paths_at, p->paths);
	p->voices++;
	p->paths = 0;
	tbd__u32(&p->out, person);
	p->paths_at = p->out.n;
	tbd__u32(&p->out, 0);
}

void tbd_plan_path(tbd_plan *p, const tbd_path *x) {
	unsigned char head[2];
	int i;
	head[0] = (unsigned char)x->effect;
	head[1] = (unsigned char)x->ear;
	p->paths++;
	tbd_out_add(&p->out, head, 2);
	tbd__name(&p->out, x->key);
	tbd__f64(&p->out, x->gain);
	tbd__f64(&p->out, x->left);
	tbd__f64(&p->out, x->right);
	tbd__f64(&p->out, x->left_delay);
	tbd__f64(&p->out, x->right_delay);
	tbd__f64(&p->out, x->low_pass);
	tbd__f64(&p->out, x->noise);
	if (x->effect != TBD_EFFECT_CUSTOM)
		return;
	for (i = 0; i < 16; i++) {
		uint32_t bits;
		memcpy(&bits, &x->params[i], 4);
		tbd__u32(&p->out, bits);
	}
}

static void tbd__plan_clicks(tbd_plan *p) {
	if (p->clicks_at)
		return;
	tbd__plan_count(p, p->paths_at, p->paths);
	p->clicks_at = p->out.n;
	tbd__u32(&p->out, 0);
}

void tbd_plan_click(tbd_plan *p, const tbd_click *c) {
	unsigned char head[2];
	tbd__plan_clicks(p);
	p->clicks++;
	head[0] = (unsigned char)((c->start ? 1 : 0) | (c->own ? 2 : 0));
	head[1] = (unsigned char)c->ear;
	tbd_out_add(&p->out, head, 2);
	tbd__u16(&p->out, c->group);
	tbd__f64(&p->out, c->volume);
	tbd__name(&p->out, c->model);
	tbd__name(&p->out, c->family);
	tbd__name(&p->out, c->radio);
}

int32_t tbd_plan_set(tbd_plan *p) {
	tbd__plan_clicks(p);
	if (p->out.failed)
		return TBD_TOO_LARGE;
	tbd__put32(p->out.p + 12, p->voices);
	tbd__put32(p->out.p + p->clicks_at, p->clicks);
	return tbd_host_voice_set(p->out.p, p->out.n);
}

/* ---- the rest ---- */

int32_t tbd_mic_set(int shut, int open) { return tbd_host_mic_set((shut ? 1u : 0u) | (open ? 2u : 0u)); }
int32_t tbd_self_name(const char *name) { return tbd_host_self_name(name, tbd__len(name)); }
int32_t tbd_self_channel(uint64_t id, const char *password) { return tbd_host_self_channel(id, password, tbd__len(password)); }
int32_t tbd_server_want(void) { return tbd_host_server_want(); }

int32_t tbd_peers_state(const void *p, uint32_t n) { return tbd_host_peers_state(p, n); }
int32_t tbd_peers_event(uint32_t to, const void *p, uint32_t n) { return tbd_host_peers_event(to, p, n); }

static void tbd__names(tbd_out *o, const char *name, const char *const *list, uint32_t count) {
	uint32_t i;
	tbd__key(o, name);
	tbd_out_text(o, "[");
	for (i = 0; i < count; i++) {
		if (i)
			tbd_out_text(o, ",");
		tbd_out_string(o, list[i]);
	}
	tbd_out_text(o, "]");
}

int32_t tbd_route_set(const tbd_route *r) {
	tbd_out *o;
	int i;
	if (!r)
		return tbd_host_route_set(NULL, 0);
	o = tbd__object();
	tbd__key(o, "pos");
	for (i = 0; i < 3; i++) {
		tbd_out_text(o, i ? "," : "[");
		tbd_out_number(o, r->pos[i]);
	}
	tbd_out_text(o, "]");
	tbd__number(o, "radius", r->radius);
	tbd__names(o, "hears", r->hears, r->hears_count);
	tbd__names(o, "speaks", r->speaks, r->speaks_count);
	tbd_out_text(o, "}");
	return o->failed ? TBD_TOO_LARGE : tbd_host_route_set(o->p, o->n);
}

int32_t tbd_chat_send(const char *text) { return tbd_host_chat_send(text, tbd__len(text)); }
int32_t tbd_person_mute(uint32_t id, int on) { return tbd_host_person_mute(id, on ? 1 : 0); }
int32_t tbd_person_move(uint32_t id, uint64_t channel) { return tbd_host_person_move(id, channel); }

void tbd_sound_init(tbd_sound *s, const char *file) {
	memset(s, 0, sizeof *s);
	s->file = file;
	s->gain = s->left = s->right = 1;
}

static tbd_out *tbd__sound(const tbd_sound *s) {
	tbd_out *o = tbd__object();
	tbd__member(o, "file", s->file);
	tbd__key(o, "gain");
	tbd_out_number(o, s->gain);
	tbd__number(o, "ear", s->ear);
	tbd__flag(o, "placed", s->placed);
	tbd__number(o, "left", s->left);
	tbd__number(o, "right", s->right);
	tbd__number(o, "leftDelay", s->left_delay);
	tbd__number(o, "rightDelay", s->right_delay);
	tbd__flag(o, "loop", s->loop);
	tbd_out_text(o, "}");
	return o;
}

int32_t tbd_sound_play(const tbd_sound *s) {
	tbd_out *o = tbd__sound(s);
	return o->failed ? TBD_TOO_LARGE : tbd_host_sound_play(o->p, o->n);
}

int32_t tbd_sound_move(uint32_t id, const tbd_sound *s) {
	tbd_out *o = tbd__sound(s);
	return o->failed ? TBD_TOO_LARGE : tbd_host_sound_move(id, o->p, o->n);
}

int32_t tbd_sound_stop(uint32_t id) { return tbd_host_sound_stop(id); }
int32_t tbd_sound_load(const char *name, const void *p, uint32_t n) { return tbd_host_sound_load(name, tbd__len(name), p, n); }

int32_t tbd_audio_params(const void *p, uint32_t n) { return tbd_host_audio_params(p, n); }
int32_t tbd_audio_report(void *buf, uint32_t room) { return tbd_host_audio_report(buf, room); }

/* ---- what is shown ---- */

void tbd_ui_begin(tbd_out *o) {
	tbd_out_clear(o);
	tbd_out_text(o, "[");
}

static void tbd__node(tbd_out *o, const tbd_node *n) {
	uint32_t i, k;
	if (o->comma)
		tbd_out_text(o, ",");
	o->comma = 0;
	tbd_out_text(o, "{");
	tbd__member(o, "kind", n->kind);
	tbd__member(o, "id", n->id);
	tbd__member(o, "setting", n->setting);
	tbd__member(o, "label", n->label);
	tbd__member(o, "text", n->text);
	tbd__member(o, "note", n->note);
	tbd__member(o, "unit", n->unit);
	tbd__member(o, "level", n->level);
	tbd__member(o, "style", n->style);
	tbd__flag(o, "mono", n->mono);
	tbd__flag(o, "disabled", n->disabled);
	tbd__flag(o, "inline", n->side_by_side);
	if (n->value_kind != TBD_NO_VALUE) {
		tbd__key(o, "value");
		if (n->value_kind == TBD_BOOL)
			tbd_out_text(o, n->number != 0 ? "true" : "false");
		else if (n->value_kind == TBD_NUMBER)
			tbd_out_number(o, n->number);
		else
			tbd_out_string(o, n->string);
	}
	tbd__number(o, "min", n->min);
	tbd__number(o, "max", n->max);
	tbd__number(o, "step", n->step);
	if (n->option_count) {
		tbd__key(o, "options");
		for (i = 0; i < n->option_count; i++) {
			tbd_out_text(o, i ? ",{" : "[{");
			o->comma = 0;
			tbd__member(o, "id", n->options[i].id ? n->options[i].id : "");
			tbd__member(o, "label", n->options[i].label);
			tbd_out_text(o, "}");
		}
		tbd_out_text(o, "]");
	}
	if (n->column_count) {
		tbd__names(o, "columns", n->columns, n->column_count);
		tbd__key(o, "rows");
		tbd_out_text(o, "[");
		for (i = 0; i < n->row_count; i++) {
			tbd_out_text(o, i ? ",[" : "[");
			for (k = 0; k < n->column_count; k++) {
				const tbd_cell *c = &n->cells[i * n->column_count + k];
				tbd_out_text(o, k ? ",{" : "{");
				o->comma = 0;
				tbd__member(o, "text", c->text ? c->text : "");
				tbd__member(o, "level", c->level);
				tbd_out_text(o, "}");
			}
			tbd_out_text(o, "]");
		}
		tbd_out_text(o, "]");
		o->comma = 1;
	}
}

void tbd_ui_add(tbd_out *o, const tbd_node *n) {
	tbd__node(o, n);
	tbd_out_text(o, "}");
	o->comma = 1;
}

void tbd_ui_group(tbd_out *o, const tbd_node *n) {
	tbd__node(o, n);
	tbd_out_text(o, ",\"children\":[");
	o->comma = 0;
}

void tbd_ui_end(tbd_out *o) {
	tbd_out_text(o, "]}");
	o->comma = 1;
}

int32_t tbd_ui_set(uint32_t surface, tbd_out *o) {
	tbd_out_text(o, "]");
	return o->failed ? TBD_TOO_LARGE : tbd_host_ui_set(surface, o->p, o->n);
}

int32_t tbd_status(const char *text, const char *level) {
	tbd_out *o = tbd__object();
	tbd__member(o, "text", text ? text : "");
	tbd__member(o, "level", level);
	tbd_out_text(o, "}");
	return o->failed ? TBD_TOO_LARGE : tbd_host_ui_set(TBD_UI_STATUS, o->p, o->n);
}

int32_t tbd_notice(uint32_t level, const char *text) { return tbd_host_ui_notice(level, text, tbd__len(text)); }
int32_t tbd_game_files(uint32_t what, const char *folder) { return tbd_host_game_files(what, folder, tbd__len(folder)); }

int32_t tbd_data_write(const char *name, const void *p, uint32_t n) { return tbd_host_data_write(name, tbd__len(name), p, n); }
int32_t tbd_data_read(const char *name) { return tbd_host_data_read(name, tbd__len(name)); }
int32_t tbd_data_folder(uint32_t what) { return tbd_host_data_folder(what); }

#ifdef __cplusplus
}
#endif

#endif /* TBD_PLUGIN_IMPLEMENTATION */
