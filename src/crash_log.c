/* Crash log (in Arklite's log, AE\logs\Arklite_<date>_<time>.log).
 *
 * Wine prints nothing when Oni dies while loading a level, so faults and the exit path are
 * logged: registers plus every stack value that points into Oni.exe, Daodan or Arklite. */
#include "arklite.h"

typedef struct { u32 base, end; const char *name; } Module;
static Module g_mods[3];

static void add_module(int i, void *h, const char *name)
{
	u8 *b = h;
	if (!b) return;
	g_mods[i].base = (u32)b;
	g_mods[i].end = (u32)b + *(u32 *)(b + *(u32 *)(b + 0x3c) + 0x50);   /* SizeOfImage */
	g_mods[i].name = name;
}

static const Module *module_of(u32 a)
{
	for (int i = 0; i < 3; i++)
		if (g_mods[i].name && a >= g_mods[i].base && a < g_mods[i].end) return &g_mods[i];
	return 0;
}

static void log_stack(u32 esp)
{
	u32 top;
	int n = 0;
	__asm__ volatile("movl %%fs:4, %0" : "=r"(top));   /* TEB StackBase */
	for (u32 *p = (u32 *)(esp & ~3u); (u32)p < top && n < 40; p++) {
		const Module *m = module_of(*p);
		if (!m) continue;
		log_msg("  [esp+%04x] %s+%x (%08x)", (u32)p - esp, m->name, *p - m->base, *p);
		n++;
	}
}

/* A stack overflow's whole stack (c00000fd). 2026-12-06, the test build a0f93a6: a Windows host on the F1 screen
 * overflowed in its GL driver, and the 40 values above esp were one window's text drawing, 23 KB of the 1 MB stack:
 * what had filled the rest wasn't in the log (2026-11-14's, with less on top, showed Oni's window drawing 0x476400
 * recursing). Every value from esp to the stack's base that points into Oni.exe, Daodan or Arklite is counted: the
 * most frequent are logged with their counts (a recursion is a few return addresses thousands of times), then the 16
 * after the most frequent one's outermost place (what the recursion grew from), then the 8 nearest the base. Static
 * tables: an overflow leaves the handler a few KB of stack. */
#define OVF_SLOTS 1024   /* (a power of 2) */
static struct { u32 a, n; } g_ovf[OVF_SLOTS];

static void log_stack_whole(u32 esp)
{
	u32 top, total = 0, distinct = 0;
	const u32 *nearest[16];
	int nn = 0;
	__asm__ volatile("movl %%fs:4, %0" : "=r"(top));   /* TEB StackBase */
	if (top <= esp) return;
	for (const u32 *p = (const u32 *)(esp & ~3u); (u32)p < top; p++) {
		u32 v = *p, h;
		if (!module_of(v)) continue;
		total++;
		h = (v * 2654435761u) >> 22;   /* (10 bits) */
		for (u32 k = 0; k < OVF_SLOTS; k++, h = (h + 1) & (OVF_SLOTS - 1)) {
			if (!g_ovf[h].a) g_ovf[h].a = v, distinct++;
			if (g_ovf[h].a == v) {
				g_ovf[h].n++;
				break;
			}
		}
	}
	log_msg("  the whole stack: %u KB from esp to its base, %u values point into Oni.exe, Daodan or Arklite (%u different); "
	        "the most frequent:", (top - esp) / 1024, total, distinct);
	u32 first = 0;
	for (int r = 0; r < 12; r++) {
		u32 best = 0, bi = 0;
		for (u32 i = 0; i < OVF_SLOTS; i++)
			if (g_ovf[i].n > best) best = g_ovf[i].n, bi = i;
		if (!best) break;
		const Module *m = module_of(g_ovf[bi].a);
		log_msg("    %s+%x (%08x): %u times", m->name, g_ovf[bi].a - m->base, g_ovf[bi].a, best);
		if (!r) first = g_ovf[bi].a;
		g_ovf[bi].n = 0;
	}
	/* what the recursion grew from: the values above the most frequent one's outermost place */
	const u32 *outer = 0;
	for (const u32 *p = (const u32 *)(top - 4); (u32)p >= esp && first; p--)
		if (*p == first) {
			outer = p;
			break;
		}
	if (outer) {
		log_msg("  above its outermost place ([base-%05x]):", top - (u32)outer);
		for (const u32 *p = outer + 1; (u32)p < top && nn < 16; p++) {
			const Module *m = module_of(*p);
			if (!m) continue;
			log_msg("  [base-%05x] %s+%x (%08x)", top - (u32)p, m->name, *p - m->base, *p);
			nn++;
		}
	}
	nn = 0;
	for (const u32 *p = (const u32 *)(top - 4); (u32)p >= esp && nn < 8; p--)
		if (module_of(*p)) nearest[nn++] = p;
	if (nn) log_msg("  nearest the stack's base:");
	for (int i = nn - 1; i >= 0; i--) {
		const Module *m = module_of(*nearest[i]);
		log_msg("  [base-%05x] %s+%x (%08x)", top - (u32)nearest[i], m->name, *nearest[i] - m->base, *nearest[i]);
	}
}

/* A fault outside those three: which module it's in, from the loader's list (read without its
 * lock, which the crash may hold), else what the memory is. 2026-11-21, a Linux player's crash
 * at 7bcda6b0 logged "?+0": none of Wine's DLLs had that address at its preferred base. Every
 * pointer is checked readable first, so a broken list can't fault in here */
typedef struct { u32 base, alloc, alloc_protect, size, state, protect, type; } MBI;
__declspec(dllimport) u32 WINAPI VirtualQuery(const void *, MBI *, u32);

static int readable(u32 a, u32 n)
{
	MBI m;
	if (!a || !VirtualQuery((const void *)a, &m, sizeof m) || m.state != 0x1000 /* MEM_COMMIT */) return 0;
	if ((m.protect & 0x101) || !(m.protect & 0xee)) return 0;   /* no access, guard; any readable kind */
	return a + n >= a && a + n <= m.base + m.size;
}

static void where(u32 a, char *out, u32 size)
{
	u8 *peb, *head, *e;
	u32 count = 0;
	MBI m;

	__asm__ volatile("movl %%fs:0x30, %0" : "=r"(peb));
	head = readable((u32)peb + 0x0c, 4) && readable(*(u32 *)(peb + 0x0c) + 0x0c, 8) ? *(u8 **)(peb + 0x0c) + 0x0c : 0;
	for (e = head ? *(u8 **)head : 0; e && e != head && count < 512 && readable((u32)e, 0x34); e = *(u8 **)e, count++) {
		u32 base = *(u32 *)(e + 0x18), len = *(u32 *)(e + 0x20), blen = *(const u16 *)(e + 0x2c) / 2;
		const u16 *name = *(const u16 **)(e + 0x30);
		char n[64];
		u32 i;
		if (a < base || a - base >= len) continue;
		if (!name || !readable((u32)name, blen * 2)) blen = 0;
		for (i = 0; i < blen && i < sizeof n - 1; i++) n[i] = name[i] < 0x80 ? (char)name[i] : '?';
		n[i] = 0;
		fmt(out, "%s+%x (loaded at %08x, %u KB)", i ? n : "a module without a name", a - base, base, len >> 10);
		return;
	}
	if (!VirtualQuery((const void *)a, &m, sizeof m) || m.state != 0x1000) {
		str_cpy(out, size, "no module: memory that isn't committed");
		return;
	}
	if (m.type == 0x1000000 && readable(m.alloc, 0x40) && *(const u16 *)m.alloc == 0x5a4d) {   /* MEM_IMAGE, "MZ" */
		u32 pe = m.alloc + *(const u32 *)(m.alloc + 0x3c), exp, nm;
		if (readable(pe, 0x80) && (exp = *(const u32 *)(pe + 0x78)) && readable(m.alloc + exp, 0x10) &&
		    (nm = *(const u32 *)(m.alloc + exp + 0x0c)) && readable(m.alloc + nm, 1)) {
			char n[64];
			u32 i;
			for (i = 0; i < sizeof n - 1 && readable(m.alloc + nm + i, 1) && ((const char *)m.alloc)[nm + i]; i++)
				n[i] = ((const char *)m.alloc)[nm + i];
			n[i] = 0;
			fmt(out, "%s+%x (an image at %08x the loader doesn't list)", n, a - m.alloc, m.alloc);
			return;
		}
		fmt(out, "an image at %08x without an export name, +%x", m.alloc, a - m.alloc);
		return;
	}
	fmt(out, "no module: %s memory, allocated at %08x, protection %x", m.type == 0x40000 ? "mapped" : m.type == 0x20000 ? "private" :
	    "other", m.alloc, m.protect);
}

/* The game's tick for a fault's lines and its report (0: no level): read with care, the game may be the broken part */
u32 crash_game_tick(void)
{
	u32 gs = readable(0x5ece7c, 4) ? *(const u32 *)0x5ece7c : 0;   /* ONgGameState */
	return gs && readable(gs + 0x144, 4) ? *(const u32 *)(gs + 0x144) : 0;
}

static int g_faults;
static u32 g_last_at, g_last_ms;

__declspec(dllimport) int WINAPI TerminateProcess(HANDLE, u32);
__declspec(dllimport) u32 WINAPI GetTickCount(void);

static long WINAPI fault_handler(u32 **info)
{
	u32 *rec = info[0];       /* EXCEPTION_RECORD */
	u8 *ctx = (u8 *)info[1];  /* i386 CONTEXT */
	u32 code = rec[0];
	const Module *m = module_of(rec[3]);
#define R(off) (*(u32 *)(ctx + (off)))

	if (code < 0xc0000000u || g_faults >= 8) return 0;   /* EXCEPTION_CONTINUE_SEARCH */
	g_faults++;
	log_msg("FAULT %08x at %08x (%s+%x), %s %08x", code, rec[3], m ? m->name : "?",
	        m ? rec[3] - m->base : 0, rec[5] ? "write" : "read", rec[4] > 1 ? rec[6] : 0);
	if (!m) {
		char in[160];
		where(rec[3], in, sizeof in);
		log_msg("  in %s", in);
	}
	log_msg("  eax=%08x ebx=%08x ecx=%08x edx=%08x esi=%08x edi=%08x ebp=%08x esp=%08x",
	        R(0xb0), R(0xa4), R(0xac), R(0xa8), R(0xa0), R(0x9c), R(0xb4), R(0xc4));
	{   /* what heap_check.c's journal knows of the small blocks the registers point into */
		static const char *names[] = { "eax", "ebx", "ecx", "edx", "esi", "edi" };
		static const u16 offs[] = { 0xb0, 0xa4, 0xac, 0xa8, 0xa0, 0x9c };
		for (int i = 0; i < 6; i++) heap_check_fault(names[i], R(offs[i]));
	}
	log_stack(R(0xc4));
	if (code == 0xc00000fdu) {   /* STATUS_STACK_OVERFLOW: once */
		static int whole;
		if (!whole++) log_stack_whole(R(0xc4));
	}
	if (g_faults == 1) {
		log_msg("  game tick %u, session %s, this PC's slot %d", crash_game_tick(), net_session_id(), net_local_slot());
		memory_log("at the fault");
	}
#undef R
	log_flush();   /* (the process may end in the next handler) */
	if (g_faults == 1) report_crash();   /* its log goes with the next start's problem report */
	/* the same access violation again at once: the crash's own handling ran into it (a broken
	 * heap, its lock held), and the Linux host froze there with the game on screen instead of
	 * closing. Closing now lets the others see this player gone */
	if (code == 0xc0000005u && rec[3] == g_last_at && GetTickCount() - g_last_ms < 2000) {
		log_msg("the same fault came back while handling it: closing Oni");
		log_flush();
		TerminateProcess(GetCurrentProcess(), code);
	}
	g_last_at = rec[3];
	g_last_ms = GetTickCount();
	return 0;
}

/* The DLLs loaded in Oni that aren't Windows' own (Oni.exe, Daodan, Arklite, and anything else a
 * program put in: overlays, recorders, hooks, which can change the floats' control words), by
 * name, ", " between: 1 if the list changed since the last call */
__declspec(dllimport) u32 WINAPI GetWindowsDirectoryA(char *, u32);

int modules_changed(char *out, u32 size)
{
	static u32 last;
	char win[MAX_PATH];
	u32 wn = GetWindowsDirectoryA(win, sizeof win), h = 0x811c9dc5u, n = 0, count = 0;
	u8 *peb, *head, *e;
	__asm__ volatile("movl %%fs:0x30, %0" : "=r"(peb));
	head = *(u8 **)(peb + 0x0c) + 0x0c;   /* PEB_LDR_DATA.InLoadOrderModuleList */
	out[0] = 0;
	for (e = *(u8 **)head; e && e != head && count < 512; e = *(u8 **)e, count++) {
		const u16 *full = *(const u16 **)(e + 0x28), *base = *(const u16 **)(e + 0x30);
		u32 flen = *(const u16 *)(e + 0x24) / 2, blen = *(const u16 *)(e + 0x2c) / 2, i;
		if (!base || !blen) continue;
		if (full && wn && wn < sizeof win && flen > wn) {   /* in the Windows folder (system32, syswow64...) */
			for (i = 0; i < wn; i++) {
				char a = (char)full[i], b = win[i];
				if (a >= 'A' && a <= 'Z') a += 32;
				if (b >= 'A' && b <= 'Z') b += 32;
				if (a != b && !((a == '/' || a == '\\') && (b == '/' || b == '\\'))) break;
			}
			if (i == wn && (full[i] == '\\' || full[i] == '/')) continue;
		}
		if (n + blen + 3 >= size) {
			if (n + 4 < size) str_cpy(out + n, size - n, ", ...");
			n = size - 1;
			break;
		}
		if (n) { out[n++] = ','; out[n++] = ' '; }
		for (i = 0; i < blen; i++) {
			char c = base[i] < 0x80 ? (char)base[i] : '?';
			out[n++] = c;
			h = (h ^ (u8)(c | 0x20)) * 0x01000193u;
		}
		out[n] = 0;
	}
	if (h == last) return 0;
	last = h;
	return 1;
}

/* Oni running out of memory (2026-12-05). Each of Oni's allocators (0x424a50..0x425a10, 21 places) ends a failed
 * allocation the same way: it frees its reserve (0x5711bc), shows "Sorry, Oni has run out of memory!" through
 * 0x4378c0 (1, the text) and exits with 1. No fault, so nothing reached the log and no report was sent (the
 * laptop's 8-player loads, 2026-11-30). The popup's call goes through here first: who asked (the stack), what
 * was free, and the log goes with the next start's problem report, as a crash's does. */
#define UUrError_Popup     0x4378c0u
#define OOM_TEXT           0x5323c8u
static const u32 g_oom_pushes[] = {   /* each place's push of the text */
	0x424a7a, 0x424ae0, 0x424b96, 0x424c13, 0x424c6c, 0x424cbf, 0x424e12, 0x424e69, 0x424f50, 0x424fcd, 0x42506a,
	0x425300, 0x425377, 0x42543b, 0x42550b, 0x4255ee, 0x4256a6, 0x425791, 0x425869, 0x425945, 0x4259ec };
#define OOM_SITES (sizeof g_oom_pushes / sizeof g_oom_pushes[0])
static u32 g_oom;

static void oom_popup(u32 level, const char *text)
{
	if (!g_oom++) {
		u32 esp;
		__asm__ volatile("movl %%esp, %0" : "=r"(esp));
		log_msg("memory: Oni ran out of memory and closes after its popup (game tick %u, session %s, this PC's slot %d); who asked (stack):",
		        crash_game_tick(), net_session_id(), net_local_slot());
		log_stack(esp);
		memory_log("out of memory, Oni's reserve already freed");
		log_flush();
		report_crash();
	}
	((void (*)(u32, const char *))UUrError_Popup)(level, text);
}

static void oom_install(void)
{
	u32 calls[OOM_SITES];

	for (u32 i = 0; i < OOM_SITES; i++) {   /* push text; push 1; mov [0x5711bc], 0 or a register; call the popup */
		const u8 *p = (const u8 *)g_oom_pushes[i], *q = p + 7;
		if (p[0] != 0x68 || *(const u32 *)(p + 1) != OOM_TEXT || p[5] != 0x6a || p[6] != 1) q = 0;
		else if (q[0] == 0x89) q += 6;
		else if (q[0] == 0xc7 && q[1] == 0x05) q += 10;
		else q = 0;
		if (!q || q[0] != 0xe8 || (u32)q + 5 + *(const u32 *)(q + 1) != UUrError_Popup) {
			log_msg("memory: 0x%x changed, Oni running out of memory isn't logged", g_oom_pushes[i]);
			return;
		}
		calls[i] = (u32)q;
	}
	for (u32 i = 0; i < OOM_SITES; i++) patch_call(calls[i], UUrError_Popup, (u32)oom_popup);
	log_msg("memory: Oni running out of memory is logged and reported (%u places)", (u32)OOM_SITES);
}

void crash_log_install(void *instance)
{
	add_module(0, GetModuleHandleA(0), "Oni.exe");
	add_module(1, GetModuleHandleA("binkw32.dll"), "daodan");
	add_module(2, instance, "Arklite");
	AddVectoredExceptionHandler(1, fault_handler);
	oom_install();
}

void crash_log_exit(void)
{
	u32 esp;
	__asm__ volatile("movl %%esp, %0" : "=r"(esp));
	log_msg("process exiting; stack:");
	log_stack(esp);
	log_flush();   /* (Windows ended the log's writer thread before this) */
}
