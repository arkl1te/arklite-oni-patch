/* Key bindings: Arklite's own keys (Arklite.ini [keys]) and the Options dialog's table of Oni's
 * actions (key_config.txt).
 *
 * Oni's bindings (BFW_LocalInput.c) come only from key_config.txt: at startup (0x4d4a50) Oni writes
 * the file with its defaults if it's missing, then runs its lines: "unbindall" (0x403dc0) and
 * "bind <key> to <action>" (0x403a90 turns the key's name into its code, LIrBinding_Add 0x403c60
 * binds it, one action per key; "#" starts a comment). Nothing else writes it. The table edits
 * only the bind lines of the actions it shows (and lines for a key it gave to one of them), so
 * the rest of the file stays as it was; after writing, the bindings are run again the same way.
 *
 * Arklite's keys live in Arklite.ini [keys], under Oni's key names, so key_config.txt keeps only
 * what Oni itself understands (it stays right with Arklite uninstalled).
 *
 * Key codes are Oni's (LItKeyCode: 'a', 0x81 F1...; mouse buttons 1-4). Arklite polls its keys with
 * GetAsyncKeyState, so each code also has a VK_ code (Oni's VK table 0x5293b8 read backwards). */
#include "arklite.h"

__declspec(dllimport) int WINAPI ReadFile(HANDLE, void *, u32, u32 *, void *);
__declspec(dllimport) int WINAPI CloseHandle(HANDLE);
__declspec(dllimport) short WINAPI GetAsyncKeyState(int);
void *memcpy(void *, const void *, unsigned);

#define LIgVKTranslation   ((const u8 *)0x5293b8)   /* VK_ code -> Oni key code, 0 for none */
#define LIgInputNames      ((const u8 *)0x52e220)   /* { char name[32]; u32 code; } until an empty name */
#define LIcInputNameSize   36
#define LIrBindings_RemoveAll ((void (ONI_FC *)(void))0x403dc0)
#define LIrBinding_Add     ((u32 (ONI_FC *)(u32, const char *))0x403c60)   /* ECX the key code, EDX the action */
#define LIrInitializeDeveloperKeys ((void (ONI_FC *)(void))0x404730)
#define KEY_CONFIG         "key_config.txt"

/* ---- Names -------------------------------------------------------------------------------------- */

/* Oni's name for a key code (key_config.txt and Arklite.ini): its table, else the character itself */
static void key_name(u8 code, char *out)
{
	for (const u8 *e = LIgInputNames; e[0]; e += LIcInputNameSize)
		if (*(const u32 *)(e + 32) == code) {
			str_cpy(out, 32, (const char *)e);
			return;
		}
	if (code > 32 && code < 127) { out[0] = (char)code; out[1] = 0; }
	else out[0] = 0;
}

/* The code for one of Oni's key names (case doesn't matter); 0 if it isn't one */
u8 key_code(const char *name)
{
	char c;
	unsigned n = str_len(name);
	if (!n || n >= 32) return 0;
	for (const u8 *e = LIgInputNames; e[0]; e += LIcInputNameSize)
		if (str_len((const char *)e) == n && str_ieq_n((const char *)e, name, 32)) return (u8)*(const u32 *)(e + 32);
	if (n != 1) return 0;
	c = name[0];
	if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
	return c > 32 && c < 127 ? (u8)c : 0;
}

/* What the player reads: "F4", "Left Shift", "Mouse 1", "W" */
void key_label(u8 code, char *out)
{
	static const struct { u8 code; const char *text; } names[] = {
		{ 0x08, "Backspace" }, { 0x09, "Tab" }, { 0x0d, "Enter" }, { 0x1b, "Esc" }, { 0x20, "Space" },
		{ 0x8d, "F13" }, { 0x8e, "Scroll Lock" }, { 0x8f, "Pause" }, { 0x90, "Caps Lock" },
		{ 0x91, "Left Shift" }, { 0x92, "Right Shift" }, { 0x93, "Left Ctrl" }, { 0x94, "Left Win" },
		{ 0x95, "Left Alt" }, { 0x96, "Right Alt" }, { 0x97, "Right Win" }, { 0x98, "Menu" }, { 0x99, "Right Ctrl" },
		{ 0xaa, "Insert" }, { 0xab, "Home" }, { 0xac, "Page Up" }, { 0xad, "Delete" }, { 0xae, "End" },
		{ 0xaf, "Page Down" }, { 0xb0, "Up" }, { 0xb1, "Left" }, { 0xb2, "Down" }, { 0xb3, "Right" },
		{ 0xb4, "Num Lock" }, { 0xb5, "Num /" }, { 0xb6, "Num *" }, { 0xb7, "Num -" }, { 0xb8, "Num +" },
		{ 0xb9, "Num ." }, { 0xba, "Num Enter" }, { 0xbb, "Num ," }, { 0xbc, "Num =" },
		{ 0xc7, "Left Win" }, { 0xc9, "Right Win" },
	};
	out[0] = 0;
	if (!code) return;
	if (code >= 1 && code <= 4) { fmt(out, "Mouse %d", code); return; }
	if (code >= 0x81 && code <= 0x8c) { fmt(out, "F%d", code - 0x80); return; }
	if (code >= 0xbd && code <= 0xc6) { fmt(out, "Num %d", code - 0xbd); return; }
	for (u32 i = 0; i < sizeof names / sizeof names[0]; i++)
		if (names[i].code == code) { str_cpy(out, 32, names[i].text); return; }
	if (code > 32 && code < 127) {
		out[0] = code >= 'a' && code <= 'z' ? (char)(code - 'a' + 'A') : (char)code;
		out[1] = 0;
		return;
	}
	fmt(out, "Key %d", code);
}

/* The VK_ code GetAsyncKeyState reads for a key code: left/right Shift, Ctrl and Alt before the
 * generic ones (0x10-0x12), mouse buttons 1-4 as the left, right, middle and first side button */
u32 key_vk(u8 code)
{
	static const u8 mouse[] = { 0, 0x01, 0x02, 0x04, 0x05 };
	if (!code) return 0;
	if (code <= 4) return mouse[code];
	for (u32 v = 0xa0; v <= 0xa5; v++) if (LIgVKTranslation[v] == code) return v;
	for (u32 v = 1; v < 256; v++) if (v != 0x10 && v != 0x11 && v != 0x12 && LIgVKTranslation[v] == code) return v;
	return 0;
}

/* The key code of a VK_ code (what the capture saw); 0 for a key Oni doesn't know */
u8 key_from_vk(u32 vk)
{
	switch (vk) {
	case 0x01: return 1;
	case 0x02: return 2;
	case 0x04: return 3;
	case 0x05: return 4;
	}
	return vk < 256 ? LIgVKTranslation[vk] : 0;
}

/* ---- Arklite's keys --------------------------------------------------------------------------- */

static const struct { const char *ini, *label; u8 def; } g_ak[AK_COUNT] = {
	[AK_SCREENSHOT] = { "screenshot",     "Screenshot",       0x8c },
	[AK_PHOTO]      = { "photo_mode",     "Photo mode",       0x84 },
	[AK_CHAT]       = { "chat",           "Chat",             0x0d },
	[AK_CHAR_MENU]  = { "character_menu", "Character menu",   0x82 },
	[AK_READY]      = { "ready",          "Ready",            0x83 },
	[AK_VOTE_YES]   = { "vote_yes",       "Vote yes",         'y'  },
	[AK_VOTE_NO]    = { "vote_no",        "Vote no",          'n'  },
	[AK_MUSIC]      = { "music_player",   "Music player",     'p'  },
};
static u8 g_akKey[AK_COUNT];
static u32 g_akVk[AK_COUNT];
static int g_akLoaded;

static void ak_load(void)
{
	char name[32];
	if (g_akLoaded) return;
	g_akLoaded = 1;
	for (int k = 0; k < AK_COUNT; k++) {
		GetPrivateProfileStringA("keys", g_ak[k].ini, "", name, sizeof name, ini_path());
		u8 code = key_code(skip_space(name));
		if (str_ieq_n(skip_space(name), "none", 5)) g_akKey[k] = 0;   /* (the table cleared it, or gave its key away) */
		else g_akKey[k] = code > 4 && key_vk(code) ? code : g_ak[k].def;   /* (keyboard keys only) */
		g_akVk[k] = key_vk(g_akKey[k]);
	}
}

u32 ak_vk(int k) { ak_load(); return k >= 0 && k < AK_COUNT ? g_akVk[k] : 0; }

/* At startup, before the threads that poll them */
void keys_install(void)
{
	char line[256];
	ak_load();
	line[0] = 0;
	for (int k = 0; k < AK_COUNT; k++) {
		char part[48];
		fmt(part, "%s%s %s", k ? ", " : "", g_ak[k].ini, ak_text(k));
		if (str_len(line) + str_len(part) < sizeof line) fmt(line + str_len(line), "%s", part);
	}
	log_msg("keys: %s", line);
}
u8  ak_key(int k) { ak_load(); return k >= 0 && k < AK_COUNT ? g_akKey[k] : 0; }
u8  ak_default(int k) { return k >= 0 && k < AK_COUNT ? g_ak[k].def : 0; }
const char *ak_label(int k) { return k >= 0 && k < AK_COUNT ? g_ak[k].label : ""; }

/* The key's name for a hint ("F3", "Enter"; "(no key)" when it has none) */
const char *ak_text(int k)
{
	static char text[AK_COUNT][32];
	if (k < 0 || k >= AK_COUNT) return "";
	key_label(ak_key(k), text[k]);
	if (!text[k][0]) str_cpy(text[k], sizeof text[k], "(no key)");
	return text[k];
}

/* The key went down in WM_KEYDOWN's terms (left/right variants come as the generic VK there) */
int ak_is_wm_key(int k, u32 wp)
{
	u32 vk = ak_vk(k);
	if (vk >= 0xa0 && vk <= 0xa5) vk = 0x10 + (vk - 0xa0) / 2;
	return vk && wp == vk;
}

/* In use at once and saved (Options > More... > Input) */
void ak_set(const u8 *keys)
{
	char name[32];
	ak_load();
	for (int k = 0; k < AK_COUNT; k++) {
		u8 code = keys[k] > 4 && key_vk(keys[k]) ? keys[k] : 0;
		g_akKey[k] = code;
		g_akVk[k] = key_vk(code);
		key_name(code, name);
		WritePrivateProfileStringA("keys", g_ak[k].ini, code && name[0] ? name : "none", ini_path());
	}
}

/* ---- key_config.txt ---------------------------------------------------------------------------- */

static const struct { const char *action, *label; } g_oni[] = {
	{ "forward", "Forward" }, { "backward", "Backward" }, { "stepleft", "Step left" }, { "stepright", "Step right" },
	{ "turnleft", "Turn left" }, { "turnright", "Turn right" }, { "jump", "Jump" }, { "crouch", "Crouch" },
	{ "walk", "Walk" }, { "punch", "Punch" }, { "kick", "Kick" }, { "fire1", "Fire (or punch)" },
	{ "fire2", "Alternate fire (or kick)" }, { "fire3", "Crouch (fire 3)" }, { "action", "Action" },
	{ "reload", "Reload" }, { "swap", "Swap weapon" }, { "drop", "Drop" }, { "hypo", "Use hypo" },
	{ "lookmode", "Look around" }, { "pausescreen", "Pause screen" }, { "screenshot", "Screenshot" },
};

int oni_actions(void) { return (int)(sizeof g_oni / sizeof g_oni[0]); }
const char *oni_action_label(int i) { return i >= 0 && i < oni_actions() ? g_oni[i].label : ""; }

static int oni_action_index(const char *name, unsigned n)
{
	for (int i = 0; i < oni_actions(); i++)
		if (str_len(g_oni[i].action) == n && str_ieq_n(g_oni[i].action, name, n)) return i;
	return -1;
}

#define CONFIG_MAX 16384
static char g_cfg[CONFIG_MAX];
static u32 g_cfgLen;

static int read_config(void)
{
	HANDLE f = CreateFileA(KEY_CONFIG, 0x80000000 /* GENERIC_READ */, 3, 0, 3 /* OPEN_EXISTING */, 0x80, 0);
	u32 got = 0;
	g_cfgLen = 0;
	g_cfg[0] = 0;
	if (f == INVALID_HANDLE_VALUE) return 0;
	if (!ReadFile(f, g_cfg, CONFIG_MAX - 1, &got, 0)) got = 0;
	CloseHandle(f);
	g_cfgLen = got;
	g_cfg[got] = 0;
	return 1;
}

/* One line of key_config.txt split as Oni reads it: words separated by spaces and tabs */
typedef struct { const char *w[4]; unsigned n[4]; int count; } Words;

static void split(const char *s, const char *end, Words *out)
{
	out->count = 0;
	while (s < end && out->count < 4) {
		while (s < end && (*s == ' ' || *s == '\t')) s++;
		if (s >= end) break;
		out->w[out->count] = s;
		while (s < end && *s != ' ' && *s != '\t') s++;
		out->n[out->count] = (unsigned)(s - out->w[out->count]);
		out->count++;
	}
}

static u8 word_code(const char *w, unsigned n)
{
	char name[32];
	if (n >= sizeof name) return 0;
	memcpy(name, w, n);
	name[n] = 0;
	return key_code(name);
}

/* "bind <key> to <action>": its key code, and the action's row (-1 for another action) */
static int bind_line(const Words *wd, u8 *code, int *row)
{
	if (wd->count < 4 || wd->n[0] != 4 || !str_ieq_n(wd->w[0], "bind", 4) || wd->n[2] != 2 || !str_ieq_n(wd->w[2], "to", 2))
		return 0;
	*code = word_code(wd->w[1], wd->n[1]);
	*row = oni_action_index(wd->w[3], wd->n[3]);
	return 1;
}

/* The table's rows from key_config.txt, two keys each at most (Oni's: one action per key, the
 * last line wins). 0 if there's no file. */
int oni_bindings_load(u8 (*keys)[2])
{
	for (int i = 0; i < oni_actions(); i++) keys[i][0] = keys[i][1] = 0;
	if (!read_config()) return 0;
	for (const char *s = g_cfg, *end; *s; s = *end ? end + 1 : end) {
		Words wd;
		u8 code;
		int row;
		for (end = s; *end && *end != '\n'; end++) {}
		const char *e = end > s && end[-1] == '\r' ? end - 1 : end;
		if (*s == '#') continue;
		split(s, e, &wd);
		if (wd.count == 1 && wd.n[0] == 9 && str_ieq_n(wd.w[0], "unbindall", 9)) {
			for (int i = 0; i < oni_actions(); i++) keys[i][0] = keys[i][1] = 0;
			continue;
		}
		if (!bind_line(&wd, &code, &row) || !code) continue;
		for (int i = 0; i < oni_actions(); i++) {   /* the key leaves any other action */
			if (keys[i][0] == code) { keys[i][0] = keys[i][1]; keys[i][1] = 0; }
			else if (keys[i][1] == code) keys[i][1] = 0;
		}
		if (row >= 0) {
			if (!keys[row][0]) keys[row][0] = code;
			else if (!keys[row][1] && keys[row][0] != code) keys[row][1] = code;
		}
	}
	return 1;
}

/* Oni's bindings run again from the file, as at startup */
static void run_config(void)
{
	LIrBindings_RemoveAll();
	for (const char *s = g_cfg, *end; *s; s = *end ? end + 1 : end) {
		Words wd;
		char action[32];
		u8 code;
		int row;
		for (end = s; *end && *end != '\n'; end++) {}
		const char *e = end > s && end[-1] == '\r' ? end - 1 : end;
		if (*s == '#') continue;
		split(s, e, &wd);
		if (wd.count == 1 && wd.n[0] == 9 && str_ieq_n(wd.w[0], "unbindall", 9)) { LIrBindings_RemoveAll(); continue; }
		if (!bind_line(&wd, &code, &row) || !code || wd.n[3] >= sizeof action) continue;
		memcpy(action, wd.w[3], wd.n[3]);
		action[wd.n[3]] = 0;
		LIrBinding_Add(code, action);
	}
	if (dev_mode()) LIrInitializeDeveloperKeys();   /* (developer mode keeps its keys) */
}

/* key_config.txt with these rows, changed as little as can be: a bind line that still holds stays
 * where it is; one that doesn't (a shown action's key that changed, or another action's key that
 * one of them took) goes, and the new pairs go where the first of those was (at the end if none).
 * Everything else stays byte for byte. Then Oni binds from it again. 1 if written. */
static void out_line(char *out, u32 *n, u32 size, const char *key, const char *action, const char *nl)
{
	char line[96];
	fmt(line, "bind %s to %s%s", key, action, nl);
	if (*n + str_len(line) < size) { memcpy(out + *n, line, str_len(line)); *n += str_len(line); }
}

int oni_bindings_save(const u8 (*keys)[2])
{
	static char out[CONFIG_MAX + 2048];
	u8 kept[32][2];   /* the pairs a kept line already binds */
	u32 n = 0;
	int placed = 0, have = read_config();
	const char *nl = "\r\n";

	for (int i = 0; i < oni_actions(); i++) kept[i][0] = kept[i][1] = 0;
	if (have && g_cfgLen && !str_contains_i(g_cfg, "\r\n")) nl = "\n";
	/* which lines stay */
	for (const char *s = g_cfg, *end; have && *s; s = *end ? end + 1 : end) {
		Words wd;
		u8 code;
		int row;
		for (end = s; *end && *end != '\n'; end++) {}
		const char *e = end > s && end[-1] == '\r' ? end - 1 : end;
		if (*s == '#') continue;
		split(s, e, &wd);
		if (bind_line(&wd, &code, &row) && row >= 0 && code)
			for (int k = 0; k < 2; k++)
				if (keys[row][k] == code) kept[row][k] = 1;
	}
	for (const char *s = g_cfg, *end; have && *s; s = *end ? end + 1 : end) {
		Words wd;
		u8 code;
		int row, drop = 0;
		for (end = s; *end && *end != '\n'; end++) {}
		const char *e = end > s && end[-1] == '\r' ? end - 1 : end;
		if (*s != '#') {
			split(s, e, &wd);
			if (bind_line(&wd, &code, &row)) {
				if (row >= 0) drop = !code || !(keys[row][0] == code || keys[row][1] == code);
				else for (int i = 0; i < oni_actions() && !drop; i++) drop = code && (keys[i][0] == code || keys[i][1] == code);
			}
		}
		if (drop && !placed) {   /* the new pairs here */
			placed = 1;
			for (int i = 0; i < oni_actions(); i++)
				for (int k = 0; k < 2; k++) {
					char name[32];
					key_name(keys[i][k], name);
					if (keys[i][k] && name[0] && !kept[i][k]) out_line(out, &n, sizeof out, name, g_oni[i].action, nl);
				}
		}
		if (drop) continue;
		u32 len = (u32)((*end ? end + 1 : end) - s);
		if (n + len < sizeof out) { memcpy(out + n, s, len); n += len; }
	}
	if (!placed) {
		int any = 0;
		for (int i = 0; i < oni_actions(); i++) for (int k = 0; k < 2; k++) any |= keys[i][k] && !kept[i][k];
		if (!have) {   /* no file: Oni's own start */
			const char *head = "unbindall";
			memcpy(out + n, head, str_len(head)); n += str_len(head);
			memcpy(out + n, nl, str_len(nl)); n += str_len(nl);
		} else if (any && n && out[n - 1] != '\n') {
			memcpy(out + n, nl, str_len(nl)); n += str_len(nl);
		}
		for (int i = 0; i < oni_actions(); i++)
			for (int k = 0; k < 2; k++) {
				char name[32];
				key_name(keys[i][k], name);
				if (keys[i][k] && name[0] && !kept[i][k]) out_line(out, &n, sizeof out, name, g_oni[i].action, nl);
			}
	}

	HANDLE f = CreateFileA(KEY_CONFIG, 0x40000000 /* GENERIC_WRITE */, 0, 0, 2 /* CREATE_ALWAYS */, 0x80, 0);
	u32 written = 0;
	int ok;
	if (f == INVALID_HANDLE_VALUE) {
		log_msg("keys: couldn't write " KEY_CONFIG);
		return 0;
	}
	ok = WriteFile(f, out, n, &written, 0) && written == n;
	CloseHandle(f);
	if (!ok) {
		log_msg("keys: couldn't write " KEY_CONFIG);
		return 0;
	}
	memcpy(g_cfg, out, n < CONFIG_MAX - 1 ? n : CONFIG_MAX - 1);
	g_cfgLen = n < CONFIG_MAX - 1 ? n : CONFIG_MAX - 1;
	g_cfg[g_cfgLen] = 0;
	run_config();
	log_msg("keys: " KEY_CONFIG " written (%u bytes) and bound again", n);
	return 1;
}

/* Oni's defaults for the shown actions: the key_config.txt Oni writes when there's none (0x4d4a50,
 * its lines at 0x54d458 on, in that order) */
void oni_bindings_defaults(u8 (*keys)[2])
{
	static const struct { const char *key, *action; } def[] = {
		{ "w", "forward" }, { "a", "stepleft" }, { "s", "backward" }, { "d", "stepright" }, { "q", "swap" },
		{ "e", "drop" }, { "f", "punch" }, { "c", "kick" }, { "space", "jump" }, { "mousebutton1", "fire1" },
		{ "mousebutton2", "fire2" }, { "mousebutton3", "fire3" }, { "fkey1", "pausescreen" }, { "v", "lookmode" },
		{ "leftshift", "crouch" }, { "rightshift", "crouch" }, { "capslock", "walk" }, { "leftcontrol", "action" },
		{ "rightcontrol", "action" }, { "tab", "hypo" }, { "r", "reload" }, { "fkey13", "screenshot" },
		{ "p", "forward" }, { "l", "stepleft" }, { "apostrophe", "stepright" }, { "semicolon", "backward" },
		{ "o", "swap" }, { "leftbracket", "drop" }, { "k", "punch" }, { "comma", "kick" }, { "enter", "walk" },
	};
	for (int i = 0; i < oni_actions(); i++) keys[i][0] = keys[i][1] = 0;
	for (u32 d = 0; d < sizeof def / sizeof def[0]; d++) {
		int row = oni_action_index(def[d].action, str_len(def[d].action));
		u8 code = key_code(def[d].key);
		if (row < 0 || !code) continue;
		if (!keys[row][0]) keys[row][0] = code;
		else if (!keys[row][1]) keys[row][1] = code;
	}
}

/* ---- Oni's bindings, live --------------------------------------------------------------------- */

typedef struct { u32 input; const void *action; } LItBinding;
#define LIgBindingArray ((volatile LItBinding *)0x55fa20)

/* A key bound to that action (its description in Oni's table, e.g. pausescreen 0x52de0c) is down */
int oni_action_down(u32 action)
{
	for (int i = 0; i < 100; i++) {
		u32 vk;
		if (!LIgBindingArray[i].input || (u32)LIgBindingArray[i].action != action) continue;
		vk = key_vk((u8)LIgBindingArray[i].input);
		if (vk && (GetAsyncKeyState((int)vk) & 0x8000)) return 1;
	}
	return 0;
}
