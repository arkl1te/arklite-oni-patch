#include "arklite.h"

void *memset(void *, int, unsigned);
void *memcpy(void *, const void *, unsigned);

__declspec(dllimport) int WINAPI ReadFile(HANDLE, void *, u32, u32 *, void *);
__declspec(dllimport) int WINAPI CloseHandle(HANDLE);

typedef struct { u32 type; u32 val; } BslValue;
typedef u16 (ONI_FC *BslCommand)(void *, u32, BslValue *, u32 *, u8 *, BslValue *);
typedef u8 (ONI_FC *ObjectVisitor)(u8 *, u32);

#define ONgGameState             (*(u8 **)0x5ece7c)
#define ONgGameSettings          (*(u8 **)0x5ecbfc)
#define GS_TICK(gs)              (*(u32 *)((gs) + 0x144))
#define GS_LEVEL(gs)             (*(u8 **)((gs) + 0x150))
#define GS_PLAYER(gs)            (*(u8 **)((gs) + 0xac))
#define GS_CHARACTERS(gs)        ((gs) + 0x1260)
#define GS_ACTIVE_STOCK          0xb6268
#define CHARACTER_SLOTS          (*(u16 *)(0x4dac95 + 3))
#define CHARACTER_SIZE           0x16a0
#define ACTIVE_SIZE              0x2838
#define CHARACTERS_MAX           256

#define CHR_ACTIVE(c)            (*(u16 *)((c) + 2))
#define CHR_FLAGS(c)             (*(u32 *)((c) + 4))
#define CHR_IN_USE               0x8000
#define CHR_DEAD                 0x1
#define CHR_HASTY_ANIM           0x10
#define CHR_CLASS(c)             (*(u8 **)((c) + 0xc))
#define CHR_HEALTH(c)            (*(u32 *)((c) + 0x38))
#define CHR_MAX_HEALTH(c)        (*(u32 *)((c) + 0x3c))
#define CHR_POSITION(c)          ((float *)((c) + 0x160))
#define CHR_FACING(c)            (*(float *)((c) + 0x16c))
#define CHR_WEAPON(c)            (*(u8 **)((c) + 0x194))

#define ACT_MOVEMENT(a)          ((float *)((a) + 0xc4))
#define ACT_OFF_GROUND_FRAMES(a) (*(u16 *)((a) + 0xe0))
#define ACT_AIR_FLAGS(a)         (*(u16 *)((a) + 0xf4))
#define ACT_AIR_FRAMES(a)        (*(u16 *)((a) + 0xf6))
#define ACT_AIR_VELOCITY(a)      ((float *)((a) + 0xf8))
#define ACT_JUMP_BUILT(a)        (*(u8 *)((a) + 0x110))
#define ACT_CARRIED_TICKS(a)     (*(u16 *)((a) + 0x112))
#define AIR_JUMPED               0x1
#define ACT_ANIMATION(a)         (*(u8 **)((a) + 0x1af8))
#define ACT_STITCHING(a)         (*(u8 *)((a) + 0x1b08))
#define ACT_ANIM_FRAME(a)        (*(u16 *)((a) + 0x1c88))
#define ACT_OVERLAY(a, i)        ((a) + 0x1c58 + (i) * 12)
#define ACT_INPUT_EDGES(a)       ((u32 *)((a) + 0x2178))
#define ACT_AIM(a)               ((float *)((a) + 0x21bc))
#define ACT_JUMP_REQUESTS(a)     ((a) + 0x21dc)
#define ACT_FIRE_REQUESTS(a)     ((a) + 0x21df)
#define ACT_PART_POSITION(a, i)  ((float *)((a) + 0x2278 + (i) * 0x30 + 0x24))
#define BODY_PARTS               19
#define OVERLAY_ANIMATION(o)     (*(u8 **)(o))
#define OVERLAY_FRAME(o)         (*(u16 *)((o) + 4))
#define INVENTORY_OVERLAY        1
#define OVERLAYS                 2

#define TRAM_ATTACKS(t)          (*(u8 **)((t) + 0x0c))
#define TRAM_TAKE_DAMAGES(t)     (*(u8 **)((t) + 0x10))
#define TRAM_THROW(t)            (*(void **)((t) + 0x1c))
#define TRAM_FLAGS(t)            (*(u32 *)((t) + 0x34))
#define TRAM_SOUND_NAME(t)       (*(u32 *)((t) + 0x150))
#define TRAM_SOUND_FRAME(t)      (*(u16 *)((t) + 0x154))
#define TRAM_TYPE(t)             (*(u16 *)((t) + 0x15a))
#define TRAM_FROM_STATE(t)       (*(u16 *)((t) + 0x15e))
#define TRAM_TO_STATE(t)         (*(u16 *)((t) + 0x160))
#define TRAM_DURATION(t)         (*(u16 *)((t) + 0x166))
#define TRAM_ACTION_FRAME(t)     (*(u16 *)((t) + 0x174))
#define TRAM_ATTACK_COUNT(t)     (*(u8 *)((t) + 0x17a))
#define TRAM_TAKE_DAMAGE_COUNT(t) (*(u8 *)((t) + 0x17b))
#define TRAM_THROWN_FLAG         0x10000
#define ATTACK_SIZE              0x20
#define ATTACK_PARTS(k)          (*(u32 *)(k))
#define ATTACK_FIRST_FRAME(k)    (*(u16 *)((k) + 0xe))
#define ATTACK_LAST_FRAME(k)     (*(u16 *)((k) + 0x10))
#define TAKE_DAMAGE_FRAME(d)     (*(u16 *)((d) + 2))

#define ANIM_KICK_FORWARD        26
#define ANIM_PICKUP_OBJECT       0x9d
#define ANIM_PICKUP_RIFLE        0x9f
#define ANIM_PICKUP_OBJECT_MID   0xe3
#define ANIM_PICKUP_RIFLE_MID    0xe5
#define ANIM_HOLSTER             0xa0
#define ANIM_DRAW_RIFLE          0xa2
#define ANIM_RELOAD_FIRST        0xa4
#define ANIM_RELOAD_LAST         0xab

#define STATE_SLIDING            4
#define STATE_RUN_SLIDE          12
#define STATE_FALLEN_BACK        18
#define STATE_RUN_BACK_SLIDE     30
#define STATE_FALLEN_FRONT       50

#define AIR_JUMP_GRAVITY(k)      (*(float *)((k) + 4))
#define AIR_MAX_VELOCITY(k)      (*(float *)((k) + 0xc))
#define AIR_JUMP_ACCEL(k)        (*(float *)((k) + 0x10))
#define AIR_JUMP_ACCEL_FRAMES(k) (*(u16 *)((k) + 0x16))
#define FLIGHT_TICKS_MAX         600
#define SOLVE_STEPS              30

#define POWERUP_TYPE(p)          (*(u32 *)((p) + 4))
#define POWERUP_POSITION(p)      ((float *)((p) + 8))
#define POWERUP_GLOW(p)          (*(void **)((p) + 0x14))
#define POWERUP_GLOW_SIZE(p)     ((float *)((p) + 0x18))
#define POWERUP_GEOMETRY(p)      (*(void **)((p) + 0x20))
#define STOCK_POWERUPS           6
#define SETTINGS_GEOMETRY(i)     (ONgGameSettings + 0x98 + (i) * 0x80)
#define SETTINGS_GLOW(i)         (ONgGameSettings + 0x418 + (i) * 0x80)
#define SETTINGS_GLOW_SIZE(i)    ((float *)(ONgGameSettings + 0x798 + (i) * 8))
#define SETTINGS_BOOSTED_HEALTH  (*(float *)ONgGameSettings)

#define WEAPON_CLASS(w)          (*(u8 **)((w) + 4))
#define WEAPON_HOLDER(w)         (*(u8 **)((w) + 8))
#define WEAPON_POSITION(w)       ((float *)((w) + 0x30))
#define WEAPON_RELOAD_WAIT(w)    (*(u16 *)((w) + 0x52))

#define OBJ_ID(o)                (*(u32 *)((o) + 4))
#define OBJ_POSITION(o)          ((float *)((o) + 0xc))
#define OBJ_ROTATION(o)          ((float *)((o) + 0x18))
#define FURN_CLASS(o)            ((const char *)((o) + 0x2c))
#define TAG_FURN                 0x4655524e
#define TAG_M3GM                 0x4d33474d
#define TAG_TXMP                 0x54584d50
#define FURNITURE_OWNER          (5u << 24)

#define LEVEL_AKEV(l)            (*(u8 **)((l) + 0x40))
#define AKEV_POINTS(e)           (*(u8 **)(e))
#define AKEV_QUADS(e)            (*(u8 **)((e) + 0x0c))
#define POINTS_COUNT(p)          (*(u32 *)((p) + 0x34))
#define POINTS_DATA(p)           ((float *)((p) + 0x38))
#define QUADS_COUNT(q)           (*(u32 *)((q) + 0x14))
#define QUADS_DATA(q)            ((q) + 0x18)
#define QUAD_SIZE                0x38
#define QUAD_TRIANGLE            0x40
#define QUAD_FLAGS(q)            (*(u32 *)((q) + 0x30))
#define QUAD_OWNER(q)            (*(u32 *)((q) + 0x34))

#define SOUND_RECEIVE_HYPO       9

#define TMrInstance_GetDataPtr   ((u16 (ONI_FC *)(u32, const char *, void *))0x4232e0)
#define OBJrObjectType_Visit     ((void (ONI_FC *)(u32, ObjectVisitor, u32))0x4d0080)
#define ONrCharacterFrame        ((void (ONI_FC *)(u8 *))0x4ddba0)
#define ONrSpeechUpdate          ((void (ONI_FC *)(u8 *))0x516a60)
#define WPrInventoryUpdate       ((void (ONI_FC *)(u8 *))0x51bad0)
#define ONrShieldUpdate          ((void (ONI_FC *)(u8 *, u8 *))0x4ef710)
#define ONrCloakUpdate           ((void (ONI_FC *)(u8 *, u8 *))0x4ef530)
#define WPrPowerupGive           ((u16 (ONI_FC *)(u8 *, u32, u32, u32, u32))0x51ca30)
#define WPrPowerupFind           ((u8 *(ONI_FC *)(u8 *, float *, float, float, u8 *, float, u8 *))0x51b3e0)
#define WPrPowerupDrop           ((u8 *(ONI_FC *)(u32, u32, u8 *, u32))0x51bd80)
#define ONrPickupPowerup         ((void (ONI_FC *)(u8 *, u8 *))0x4eda10)
#define ONrPickupWeapon          ((void (ONI_FC *)(u8 *, u8 *, u32))0x4ed770)
#define ONrUISoundPlay           ((void (ONI_FC *)(u32, void *))0x4fdac0)
#define ONrGameState_Display     ((void (*)(void))0x4fb480)
#define SLrScriptCall            ((u16 (ONI_FC *)(const char *, u32, BslValue *, u32, u32))0x477bc0)
#define SLrCommandRegister       ((u16 (ONI_FC *)(const char *, const char *, const char *, u32, void *))0x477b20)

#define CALL_CHARACTER_FRAME     0x4dd5a7
#define CALL_SPEECH_UPDATE       0x4ddbf9
#define CALL_INVENTORY_UPDATE    0x4ddd68
#define CALL_SHIELD_UPDATE       0x4e0508
#define CALL_CLOAK_UPDATE        0x4e0511
#define CALL_FIND_TO_PICK        0x4ddd07
#define CALL_GIVE_ON_PICK        0x4ddd1f
#define CALL_GIVE_IN_PICKUP      0x4eda23
#define CALL_PICKUP_POWERUP      0x4f75bf
#define CALL_PICK_WEAPON_ANIMATED 0x4ddd5b
#define CALL_PICK_WEAPON_AT_ONCE 0x4f75ac
#define CALL_PICK_WEAPON_AI      0x49f105
#define CALL_LEVEL_MAIN          0x5068b0
#define CALL_GAME_DISPLAY        0x4d47f3
#define SET_TYPE_ENTRY           0x51cc10
#define PROMPT_NAME_TABLE_READ   0x4fac99
#define STOCK_NAME_TABLE         0x5588f8
#define RECEIVABLE_TYPE_JUMP     0x51b49f
#define GLOBAL_FAILURE_RETURN    0x50ff55

#define GLOBAL_DIR               "GameDataFolder\\IGMD\\global\\"
#define GLOBAL_REF_MOV           0x50fe94   /* mov edx, "IGMD\\global" (0x55737c): the folder Oni loads the global scripts from */
#define GLOBAL_REF_STOCK         0x55737c
#define NAME_MAX                 32
#define FUNCTION_MAX             64
#define ITEMS_MAX                16
#define HANDLERS_MAX             16
#define FURNITURE_MAX            32
#define PENDING_MAX              64
#define MOD_FILES_MAX            16
#define MOD_MUTATORS_MAX         16
#define MOD_TEXT_MAX             65536
#define HIT_MARGIN               2.5f
#define DROP_BACK                2.5f
#define ATTACKS_WATCHED          8
#define POINTS_MARKED            (1u << 21)
#define SHAKE_POINTS_MAX         16384
#define SHAKE_TICKS_MAX          600
#define SHAKE_DISTANCE_MAX       4.0f
#define SHAKE_RADIANS_PER_TICK   1.2566371f
#define TICKS_PER_SECOND         60.0f

enum { PART_MOVE, PART_ATTACK, PART_RELOAD, PART_HOLSTER, PART_SLIDE, PART_GETUP, PART_JUMP, PART_PICKUP, PARTS };
enum { CALL_DRINK, CALL_PICKUP, CALL_FURNITURE };

typedef struct {
	char name[NAME_MAX];
	char model[FUNCTION_MAX];
	char on_pickup[FUNCTION_MAX];
} Item;

typedef struct {
	char furniture[NAME_MAX];
	char function[FUNCTION_MAX];
	u8 forward_kicks_only;
} FurnitureHandler;

typedef struct {
	u32 id;
	u32 handlers;
	float position[3];
	float cos_yaw, sin_yaw;
	float low[3], high[3];
	float blow[2];
	u32 shake_tick;
	u16 shake_ticks;
	float shake_distance;
	u16 first_point, point_count;
} Furniture;

typedef struct {
	u8 kind, handler;
	u16 character;
	u32 furniture;
	const char *item;
	float position[3];
} Pending;

typedef struct {
	u16 ticks[PARTS];
	u8 percent[PARTS];
	u8 body_progress, reload_progress, holster_progress, reload_wait_progress;
	u8 jumping;
	float jump_accel_scale, jump_vy;
} Boost;

typedef struct {
	u8 *animation;
	u16 frame;
	u8 landed;
} BlowWatch;

typedef struct {
	char stem[NAME_MAX];
	char main[NAME_MAX + 8];
	u8 has_main;
} ModFile;

typedef struct {
	char id[NAME_MAX];
	char name[NAME_MAX];
	char about[96];
} ModMutator;

static Item g_items[ITEMS_MAX] TICK_STATE;
static int g_item_count TICK_STATE;
static char g_pickup_handlers[HANDLERS_MAX][FUNCTION_MAX] TICK_STATE;
static int g_pickup_handler_count TICK_STATE;
static FurnitureHandler g_furniture_handlers[HANDLERS_MAX] TICK_STATE;
static int g_furniture_handler_count TICK_STATE;
static Furniture g_furniture[FURNITURE_MAX] TICK_STATE;
static int g_furniture_count TICK_STATE;
static u8 g_furniture_found TICK_STATE;
static Pending g_pending[PENDING_MAX] TICK_STATE;
static int g_pending_count TICK_STATE;
static Boost g_boosts[CHARACTERS_MAX] TICK_STATE;
static BlowWatch g_blow_watch[CHARACTERS_MAX] TICK_STATE;
static u32 g_random_tick TICK_STATE;
static u32 g_random_calls TICK_STATE;
static u8 *g_picking TICK_STATE;
static u8 g_extra_step;

static ModFile g_mod_files[MOD_FILES_MAX];
static int g_mod_file_count;
static ModMutator g_mod_mutators[MOD_MUTATORS_MAX];
static int g_mod_mutator_count;
static const char *g_prompt_names[STOCK_POWERUPS + ITEMS_MAX];
static u8 g_dropper[0x200];
static char g_text[MOD_TEXT_MAX + 1];
static u32 g_shake_points[SHAKE_POINTS_MAX];
static float g_shake_saved[SHAKE_POINTS_MAX][3];
static int g_shake_point_count;
static u8 g_furniture_marks[POINTS_MARKED / 8];
static u8 g_other_marks[POINTS_MARKED / 8];

static u8 *active_of(u8 *c)
{
	u16 a = CHR_ACTIVE(c);
	if (!a) return 0;
	return ONgGameState + char_limit_gs_offset(GS_ACTIVE_STOCK) + (a & 0xff) * ACTIVE_SIZE;
}

static int index_of(u8 *c)
{
	return (int)((c - GS_CHARACTERS(ONgGameState)) / CHARACTER_SIZE);
}

static u8 *character_at(int index)
{
	if (!ONgGameState || index < 0 || index >= CHARACTER_SLOTS || index >= CHARACTERS_MAX) return 0;
	u8 *c = GS_CHARACTERS(ONgGameState) + index * CHARACTER_SIZE;
	return CHR_FLAGS(c) & CHR_IN_USE ? c : 0;
}

static int same(const char *a, const char *b)
{
	while (*a && *a == *b) a++, b++;
	return *a == *b;
}

static int compare_names(const char *a, const char *b)
{
	while (*a && *a == *b) a++, b++;
	return (u8)*a - (u8)*b;
}

static const char *find_text(const char *s, const char *word)
{
	for (; *s; s++) {
		const char *a = s, *b = word;
		while (*b && *a == *b) a++, b++;
		if (!*b) return s;
	}
	return 0;
}

static float sine(float x) { float r; __asm__("fsin" : "=t"(r) : "0"(x)); return r; }
static float cosine(float x) { float r; __asm__("fcos" : "=t"(r) : "0"(x)); return r; }

static const char *stock_name(u32 type)
{
	return type < STOCK_POWERUPS ? ((const char **)STOCK_NAME_TABLE)[type] : "";
}

static int stock_type_named(const char *name)
{
	for (u32 i = 0; i < STOCK_POWERUPS; i++)
		if (same(name, stock_name(i))) return (int)i;
	return -1;
}

static int item_named(const char *name)
{
	for (int i = 0; i < g_item_count; i++)
		if (same(name, g_items[i].name)) return i;
	return -1;
}

static int changes_allowed(const char *command)
{
	if (bsl_tick_change_ok()) return 1;
	log_msg("mods: %s ignored: in a network game only scripts change the game", command);
	return 0;
}

static void refresh_prompt_names(void)
{
	for (int i = 0; i < STOCK_POWERUPS; i++) g_prompt_names[i] = stock_name(i);
	for (int i = 0; i < ITEMS_MAX; i++) g_prompt_names[STOCK_POWERUPS + i] = i < g_item_count ? g_items[i].name : "";
}

static void queue_call(u8 kind, int handler, u8 *c, u32 furniture, const char *item, const float *position)
{
	if (g_pending_count >= PENDING_MAX) {
		log_msg("mods: too many script calls in one tick, one dropped (tick %u)", GS_TICK(ONgGameState));
		return;
	}
	Pending *p = &g_pending[g_pending_count++];
	p->kind = kind;
	p->handler = (u8)handler;
	p->character = (u16)index_of(c);
	p->furniture = furniture;
	p->item = item;
	memcpy(p->position, position, sizeof p->position);
}

static void queue_pickup_event(u8 *c, const char *item, const float *position)
{
	for (int h = 0; h < g_pickup_handler_count; h++) queue_call(CALL_PICKUP, h, c, 0, item, position);
}

/* A script function the engine runs keeps its context: SLrSchedule_Function_Script (0x47d25f on)
 * makes one (SLrContext_New 0x4784b0: 0xdcc bytes of BSL's heap, +0xdc8 the caller's reference to
 * it), runs the function and returns, its delete left out (OniFoxed: "// SLrContext_Delete(context);").
 * Oni itself calls few functions so; a mod's handlers run at every kick and pickup. Test 2026-12-06
 * (single player, a forward kick every 2 s at Condemned's vending machine): each kick's two calls
 * left 50304 bytes in use, a new 1 MB subheap about every 20 kicks; in the hotspot test of
 * 2026-12-05 those subheaps grew Oni's heap inside ticks, past what a rollback can take back.
 * So in network games (see "Only in network games" below) the call keeps a reference to its context
 * and deletes it (SLrContext_Delete 0x4784f0) once the function is done: unless a task of BSL's
 * scheduler (32 of 0x70 bytes at 0x6574c0, +0 the type, 0 unused) holds it, a function that sleeps
 * or waits; then only the reference goes. */
#define SLrContext_Delete        ((void (ONI_FC *)(void *))0x4784f0)
#define SLgScheduleTasks         ((const u32 *)0x6574c0)
#define SL_TASKS                 32
#define SL_TASK_WORDS            (0x70 / 4)
#define SL_CONTEXT_REFERENCE(c)  (*(void **)((u8 *)(c) + 0xdc8))

static int bsl_context_scheduled(const void *context)
{
	for (int t = 0; t < SL_TASKS; t++) {
		const u32 *task = SLgScheduleTasks + t * SL_TASK_WORDS;
		if (!task[0]) continue;
		for (int w = 1; w < SL_TASK_WORDS; w++)
			if (task[w] == (u32)context) return 1;
	}
	return 0;
}

static u32 g_bsl_freed, g_bsl_waiting;

/* A function's parameters, too, stay in BSL's heap: SLrParse_FuncStack_Push (inlined at 0x47b2bc) puts each in a
 * symbol of 0x10e0 bytes at the new function state's scope level 1, and nothing leaves that level: the body's
 * braces leave only their own (SLrScript_Database_Scope_Leave 0x4796e0), the pop (inlined at 0x47b660, 0x47cb57)
 * just lowers funcTOS, and a return from inside braces skips their leave too. Test 2026-12-06 (the kick rig above,
 * three handlers of five parameters): with the contexts deleted, a kick still left 68352 bytes in use, 15 symbols
 * and a sleeping handler's context, to the byte. So the symbols a function state still holds go when its slot is
 * used again (the push's clear, three inlined copies, hooked) and when its context is deleted (0x4784f0, all six
 * slots). A context's function state: 0x248 bytes from +4; its symbols by scope level at +0x15c (8 levels), a
 * symbol's next at +0x10dc; UUrMemory_Heap_Block_Delete 0x425270 (ECX the heap, EDX the block). The database heap
 * is reset only with the scheduler, at a level's start (SLrScript_LevelBegin), so no older context is deleted
 * after a reset.
 * Only in network games (net_active: hosting, joined, or a dedicated server), where BSL's heap growing inside ticks
 * is what a rollback can't take back. In single player BSL runs as Oni and v0.8.0 run it (user, 2026-12-06): the
 * push's clear frees nothing (its own stosd clears the slot, as stock), the context delete is Oni's own (the
 * reference cleared, the block freed: 0x4784f0..0x47850d), and call_script keeps no reference (below). A symbol
 * or context made before a network game starts and freed in it is a block of the same heap, so a switch either way
 * mid-level is safe: freed, or left as Oni leaves it. */
#define SL_FUNC_STATE_SIZE    0x248
#define SL_FUNC_STATES        6
#define SL_SYMBOL_LISTS       0x15c
#define SL_SCOPE_LEVELS       8
#define SL_SYMBOL_NEXT        0x10dc
#define SL_CONTEXT_DELETE_FN  0x4784f0
#define UUrMemory_Heap_Block_Delete ((void (ONI_FC *)(void *, void *))0x425270)
#define SLgDatabaseHeapPtr    (*(void *const *)0x5ea4d8)

static u32 g_bsl_symbols_freed;

__attribute__((used)) static void __cdecl bsl_free_symbols(u8 *state)
{
	void **lists = (void **)(state + SL_SYMBOL_LISTS);
	if (!net_active()) return;   /* (single player: as Oni, see above) */
	for (int l = 0; l < SL_SCOPE_LEVELS; l++) {
		u8 *s = lists[l];
		lists[l] = 0;
		while (s) {
			u8 *next = *(u8 **)(s + SL_SYMBOL_NEXT);
			UUrMemory_Heap_Block_Delete(SLgDatabaseHeapPtr, s);
			g_bsl_symbols_freed++;
			s = next;
		}
	}
}

static void ONI_FC bsl_context_delete(u8 *context)
{
	void **reference = SL_CONTEXT_REFERENCE(context);
	for (int i = 0; i < SL_FUNC_STATES; i++) bsl_free_symbols(context + 4 + i * SL_FUNC_STATE_SIZE);
	if (reference) *reference = 0;
	UUrMemory_Heap_Block_Delete(SLgDatabaseHeapPtr, context);
}

/* The push's 12 bytes (xor eax, eax; mov edi, <state>; mov [<context> + 0xdb4], <state>; rep stosd) become a call
 * here: free what the slot holds, then do them */
#define BSL_PUSH_STUB(name, state, context) \
	__attribute__((naked)) static void name(void) \
	{ \
		__asm__ volatile( \
			"pushal\n\t" \
			"pushl %%" state "\n\t" \
			"call %c0\n\t" \
			"addl $4, %%esp\n\t" \
			"popal\n\t" \
			"xorl %%eax, %%eax\n\t" \
			"movl %%" state ", %%edi\n\t" \
			"movl %%" state ", 0xdb4(%%" context ")\n\t" \
			"rep stosl\n\t" \
			"ret\n" :: "i"(bsl_free_symbols)); \
	}
BSL_PUSH_STUB(bsl_push_console, "edx", "esi")
BSL_PUSH_STUB(bsl_push_function, "ebp", "ebx")
BSL_PUSH_STUB(bsl_push_command, "edx", "ebx")

static int bsl_symbols_install(void)
{
	static const struct { u32 at; u8 stock[12]; void (*stub)(void); } pushes[] = {
		{ 0x47b1d1, { 0x33, 0xc0, 0x8b, 0xfa, 0x89, 0x96, 0xb4, 0x0d, 0x00, 0x00, 0xf3, 0xab }, bsl_push_console },
		{ 0x47b2d9, { 0x33, 0xc0, 0x8b, 0xfd, 0x89, 0xab, 0xb4, 0x0d, 0x00, 0x00, 0xf3, 0xab }, bsl_push_function },
		{ 0x47b50e, { 0x33, 0xc0, 0x8b, 0xfa, 0x89, 0x93, 0xb4, 0x0d, 0x00, 0x00, 0xf3, 0xab }, bsl_push_command },
	};
	static const u8 delete_start[] = { 0x8b, 0x81, 0xc8, 0x0d, 0x00, 0x00 };
	for (u32 i = 0; i < sizeof pushes / sizeof pushes[0]; i++)
		if (!code_matches(pushes[i].at, pushes[i].stock, sizeof pushes[i].stock)) {
			log_msg("mods: 0x%x changed: BSL's function parameters stay in its heap", pushes[i].at);
			return 0;
		}
	if (!code_matches(SL_CONTEXT_DELETE_FN, delete_start, sizeof delete_start)) {
		log_msg("mods: 0x%x changed: BSL's function parameters stay in its heap", SL_CONTEXT_DELETE_FN);
		return 0;
	}
	for (u32 i = 0; i < sizeof pushes / sizeof pushes[0]; i++) {
		u8 b[12];
		u32 rel = (u32)pushes[i].stub - (pushes[i].at + 5);
		memset(b, 0x90, sizeof b);
		b[0] = 0xe8;
		memcpy(b + 1, &rel, 4);
		patch_write(pushes[i].at, b, sizeof b);
	}
	{
		u8 b[5] = { 0xe9 };
		u32 rel = (u32)bsl_context_delete - (SL_CONTEXT_DELETE_FN + 5);
		memcpy(b + 1, &rel, 4);
		patch_write(SL_CONTEXT_DELETE_FN, b, sizeof b);
	}
	return 1;
}

static u16 call_script(const char *function, BslValue *args, u32 count)
{
	void *context = 0;
	/* (single player: no reference, the context left as Oni leaves it; one kept with no delete would point into this
	 * stack frame once it returns) */
	u16 r = SLrScriptCall(function, count, args, 0, net_active() ? (u32)&context : 0);
	if (r) log_msg("mods: %s failed (error %u)", function, r);
	if (context) {
		if (bsl_context_scheduled(context)) {
			SL_CONTEXT_REFERENCE(context) = 0;
			g_bsl_waiting++;
		} else {
			SLrContext_Delete(context);
			g_bsl_freed++;
		}
	}
	return r;
}

/* BSL's own heap (SLgDatabaseHeap, *0x5ea4d8, made at 0x478131): 1 MB subheaps (+8 the list; a subheap: +8 blocks
 * left, +0xc next) of cache-line blocks (+4 chunk bytes, +0xc blocks a subheap). A call's context and its parameters'
 * symbols come from it (BFW_ScriptLang_Context.c, _Database.c). Hotspot test 2026-12-05, Condemned: Oni's heap grew
 * by 1 MB at vending-machine kicks (drop_soda_can), past what rollback can take back. Counted around the handlers'
 * calls, to show whether a call leaves memory in use. */
#define SLgDatabaseHeap  (*(u8 *const *)0x5ea4d8)

static u32 bsl_heap_used(u32 *subheaps)
{
	const u8 *h = SLgDatabaseHeap;
	u32 used = 0, n = 0;
	if (!h) return 0;
	u32 chunk = *(const u32 *)(h + 4), per = *(const u32 *)(h + 0xc);
	for (const u8 *s = *(const u8 *const *)(h + 8); s && n < 256; s = *(const u8 *const *)(s + 0xc), n++)
		used += per - *(const u32 *)(s + 8);
	if (subheaps) *subheaps = n;
	return per ? used * (chunk / per) : 0;
}

static u32 g_bsl_calls, g_bsl_kept, g_bsl_kept_logs, g_bsl_high;   /* (the most in use: a growth past it by 64 KB is logged) */

static void run_pending_calls(void)
{
	Pending run[PENDING_MAX];
	int n = g_pending_count;
	u32 before = bsl_heap_used(0);
	memcpy(run, g_pending, n * sizeof *run);
	g_pending_count = 0;
	for (int i = 0; i < n; i++) {
		Pending *p = &run[i];
		BslValue args[5];
		args[0].type = BSL_INT;
		args[0].val = p->character;
		if (p->kind == CALL_DRINK) {
			call_script(g_items[p->handler].on_pickup, args, 1);
			continue;
		}
		u32 at = 1;
		args[at].type = p->kind == CALL_PICKUP ? BSL_STRING : BSL_INT;
		args[at++].val = p->kind == CALL_PICKUP ? (u32)p->item : p->furniture;
		for (int k = 0; k < 3; k++) {
			args[at].type = BSL_FLOAT;
			memcpy(&args[at++].val, &p->position[k], 4);
		}
		call_script(p->kind == CALL_PICKUP ? g_pickup_handlers[p->handler] : g_furniture_handlers[p->handler].function, args, at);
	}
	u32 subheaps, after = bsl_heap_used(&subheaps);
	g_bsl_calls += n;
	if (after > before) {
		g_bsl_kept += after - before;
		if (g_bsl_kept_logs++ < 4 || after >= g_bsl_high + 65536)
			log_msg("mods: tick %u: %d script call(s) left %u more bytes of BSL's heap in use (%u now, %u subheaps of 1 MB)",
			        GS_TICK(ONgGameState), n, after - before, after, subheaps);
		if (after > g_bsl_high) g_bsl_high = after;
	}
}

static void play_pickup_sound(u8 *c)
{
	u8 *view = net_active() ? net_view_character() : GS_PLAYER(ONgGameState);
	if (c == view) ONrUISoundPlay(SOUND_RECEIVE_HYPO, 0);
}

static u16 ONI_FC set_powerup_type(u8 *p, u32 type)
{
	POWERUP_TYPE(p) = type;
	POWERUP_GEOMETRY(p) = 0;
	POWERUP_GLOW(p) = 0;
	POWERUP_GLOW_SIZE(p)[0] = POWERUP_GLOW_SIZE(p)[1] = 5.0f;
	if (type < STOCK_POWERUPS) {
		POWERUP_GLOW_SIZE(p)[0] = SETTINGS_GLOW_SIZE(type)[0];
		POWERUP_GLOW_SIZE(p)[1] = SETTINGS_GLOW_SIZE(type)[1];
		TMrInstance_GetDataPtr(TAG_M3GM, (const char *)SETTINGS_GEOMETRY(type), &POWERUP_GEOMETRY(p));
		TMrInstance_GetDataPtr(TAG_TXMP, (const char *)SETTINGS_GLOW(type), &POWERUP_GLOW(p));
		return 0;
	}
	int i = (int)type - STOCK_POWERUPS;
	if (i >= g_item_count) return 1;
	if (TMrInstance_GetDataPtr(TAG_M3GM, g_items[i].model, &POWERUP_GEOMETRY(p)) || !POWERUP_GEOMETRY(p))
		log_msg("mods: no model %s for %s", g_items[i].model, g_items[i].name);
	return 0;
}

static u8 *ONI_FC find_powerup_to_pick(u8 *c, float *at, float low, float high, u8 *target, float radius, u8 *full)
{
	g_picking = WPrPowerupFind(c, at, low, high, target, radius, full);
	return g_picking;
}

static void ONI_FC pick_up_powerup(u8 *c, u8 *p)
{
	g_picking = p;
	ONrPickupPowerup(c, p);
}

static u16 ONI_FC give_picked_powerup(u8 *c, u32 type, u32 amount, u32 ignore_limits, u32 with_sound)
{
	u8 *p = g_picking;
	float at[3];
	g_picking = 0;
	memcpy(at, p ? POWERUP_POSITION(p) : CHR_POSITION(c), sizeof at);
	if (type >= STOCK_POWERUPS) {
		int i = (int)type - STOCK_POWERUPS;
		if (i >= g_item_count) return 0;
		queue_call(CALL_DRINK, i, c, 0, g_items[i].name, at);
		queue_pickup_event(c, g_items[i].name, at);
		if (with_sound) play_pickup_sound(c);
		return 1;
	}
	u16 given = WPrPowerupGive(c, type, amount, ignore_limits, with_sound);
	if (given) queue_pickup_event(c, stock_name(type), at);
	return given;
}

static void ONI_FC pick_up_weapon(u8 *c, u8 *w, u32 magic)
{
	float at[3];
	const char *name = 0;
	if (w) {
		memcpy(at, WEAPON_POSITION(w), sizeof at);
		name = TMrInstance_GetInstanceName(WEAPON_CLASS(w));
	}
	ONrPickupWeapon(c, w, magic);
	if (w && name && WEAPON_HOLDER(w) == c) queue_pickup_event(c, name, at);
}

static void ONI_FC update_speech_unless_extra(u8 *c)
{
	if (!g_extra_step) ONrSpeechUpdate(c);
}

static void ONI_FC update_inventory_unless_extra(u8 *c)
{
	if (!g_extra_step) WPrInventoryUpdate(c);
}

static void ONI_FC update_shield_unless_extra(u8 *c, u8 *a)
{
	if (!g_extra_step) ONrShieldUpdate(c, a);
}

static void ONI_FC update_cloak_unless_extra(u8 *c, u8 *a)
{
	if (!g_extra_step) ONrCloakUpdate(c, a);
}

static int frame_has_hit(u8 *anim, u16 frame)
{
	u8 *k = TRAM_ATTACKS(anim);
	for (int i = 0; k && i < TRAM_ATTACK_COUNT(anim); i++, k += ATTACK_SIZE)
		if (frame >= ATTACK_FIRST_FRAME(k) && frame <= ATTACK_LAST_FRAME(k)) return 1;
	u8 *d = TRAM_TAKE_DAMAGES(anim);
	for (int i = 0; d && i < TRAM_TAKE_DAMAGE_COUNT(anim); i++, d += 4)
		if (TAKE_DAMAGE_FRAME(d) == frame) return 1;
	return 0;
}

static int on_ground(u8 *a)
{
	u8 *jump = ACT_JUMP_REQUESTS(a);
	return !ACT_OFF_GROUND_FRAMES(a) && !ACT_AIR_FRAMES(a) && !jump[0] && !jump[1] && !jump[2];
}

static int overlay_can_hold(u8 *o)
{
	u8 *anim = OVERLAY_ANIMATION(o);
	u16 f = OVERLAY_FRAME(o);
	if (!anim) return 1;
	if (!f || f - 1 == TRAM_ACTION_FRAME(anim)) return 0;
	return !(TRAM_SOUND_NAME(anim) && TRAM_SOUND_FRAME(anim) == f - 1);
}

static int can_skip_ahead(u8 *c, u8 *a)
{
	u8 *anim = ACT_ANIMATION(a);
	u16 frame = ACT_ANIM_FRAME(a);
	if (!anim || TRAM_THROW(anim) || (TRAM_FLAGS(anim) & TRAM_THROWN_FLAG)) return 0;
	if (frame + 1 >= TRAM_DURATION(anim) || (CHR_FLAGS(c) & CHR_HASTY_ANIM) || ACT_STITCHING(a) || !on_ground(a)) return 0;
	for (int i = 0; i < OVERLAYS; i++)
		if (!overlay_can_hold(ACT_OVERLAY(a, i))) return 0;
	return !frame_has_hit(anim, frame);
}

static void run_extra_frame(u8 *c, u8 *a)
{
	float movement[4], aim[2];
	u32 edges[4];
	u8 fire[6], *overlays[OVERLAYS];
	u16 frames[OVERLAYS];
	memcpy(movement, ACT_MOVEMENT(a), sizeof movement);
	memcpy(edges, ACT_INPUT_EDGES(a), sizeof edges);
	memcpy(fire, ACT_FIRE_REQUESTS(a), sizeof fire);
	memcpy(aim, ACT_AIM(a), sizeof aim);
	memset(ACT_MOVEMENT(a), 0, sizeof movement);
	memset(ACT_INPUT_EDGES(a), 0, sizeof edges);
	memset(ACT_FIRE_REQUESTS(a), 0, sizeof fire);
	for (int i = 0; i < OVERLAYS; i++) {
		overlays[i] = OVERLAY_ANIMATION(ACT_OVERLAY(a, i));
		frames[i] = OVERLAY_FRAME(ACT_OVERLAY(a, i));
		if (overlays[i]) OVERLAY_FRAME(ACT_OVERLAY(a, i))--;
	}
	g_extra_step = 1;
	ONrCharacterFrame(c);
	g_extra_step = 0;
	for (int i = 0; i < OVERLAYS; i++)
		if (overlays[i] && OVERLAY_ANIMATION(ACT_OVERLAY(a, i)) == overlays[i]) OVERLAY_FRAME(ACT_OVERLAY(a, i)) = frames[i];
	for (int k = 0; k < 4; k++) ACT_MOVEMENT(a)[k] += movement[k];
	memcpy(ACT_INPUT_EDGES(a), edges, sizeof edges);
	memcpy(ACT_FIRE_REQUESTS(a), fire, sizeof fire);
	memcpy(ACT_AIM(a), aim, sizeof aim);
}

static int overlay_part(u8 *anim)
{
	u16 t = TRAM_TYPE(anim);
	if (t >= ANIM_RELOAD_FIRST && t <= ANIM_RELOAD_LAST) return PART_RELOAD;
	if (t >= ANIM_HOLSTER && t <= ANIM_DRAW_RIFLE) return PART_HOLSTER;
	return -1;
}

static int can_skip_overlay_frame(u8 *o)
{
	u8 *anim = OVERLAY_ANIMATION(o);
	u16 f = OVERLAY_FRAME(o);
	if (f == TRAM_ACTION_FRAME(anim) || f + 1 >= TRAM_DURATION(anim)) return 0;
	return !(TRAM_SOUND_NAME(anim) && TRAM_SOUND_FRAME(anim) == f);
}

static void speed_up_overlay(Boost *b, u8 *a)
{
	u8 *o = ACT_OVERLAY(a, INVENTORY_OVERLAY);
	u8 *anim = OVERLAY_ANIMATION(o);
	int part = anim ? overlay_part(anim) : -1;
	if (part < 0 || !b->ticks[part]) return;
	u8 *progress = part == PART_RELOAD ? &b->reload_progress : &b->holster_progress;
	if (*progress < 200) *progress += b->percent[part];
	if (*progress < 100 || !can_skip_overlay_frame(o)) return;
	*progress -= 100;
	OVERLAY_FRAME(o)++;
}

static void speed_up_reload_wait(Boost *b, u8 *c)
{
	u8 *w = CHR_WEAPON(c);
	if (!w || !WEAPON_RELOAD_WAIT(w)) {
		b->reload_wait_progress = 0;
		return;
	}
	if (!b->ticks[PART_RELOAD] || WEAPON_RELOAD_WAIT(w) < 2) return;
	if (b->reload_wait_progress < 200) b->reload_wait_progress += b->percent[PART_RELOAD];
	if (b->reload_wait_progress < 100) return;
	b->reload_wait_progress -= 100;
	WEAPON_RELOAD_WAIT(w)--;
}

static int boosted(Boost *b)
{
	for (int i = 0; i < PARTS; i++)
		if (b->ticks[i]) return 1;
	return 0;
}

static int slide_state(u16 state)
{
	return state == STATE_SLIDING || state == STATE_RUN_SLIDE || state == STATE_RUN_BACK_SLIDE;
}

static int down_state(u16 state)
{
	return slide_state(state) || state == STATE_FALLEN_BACK || state == STATE_FALLEN_FRONT;
}

static int sliding(u8 *anim)
{
	return slide_state(TRAM_TO_STATE(anim)) && !slide_state(TRAM_FROM_STATE(anim));
}

static int picking_up(u8 *anim)
{
	u16 t = TRAM_TYPE(anim);
	return (t >= ANIM_PICKUP_OBJECT && t <= ANIM_PICKUP_RIFLE) || (t >= ANIM_PICKUP_OBJECT_MID && t <= ANIM_PICKUP_RIFLE_MID);
}

static int body_part(Boost *b, u8 *anim)
{
	int general = anim && TRAM_ATTACK_COUNT(anim) ? PART_ATTACK : PART_MOVE, part = general;
	if (!anim) return general;
	if (down_state(TRAM_FROM_STATE(anim)) && !down_state(TRAM_TO_STATE(anim))) part = PART_GETUP;
	else if (picking_up(anim)) part = PART_PICKUP;
	return b->ticks[part] ? part : general;
}

static void slide_further(Boost *b, u8 *a)
{
	float scale = 1.0f + (float)b->percent[PART_SLIDE] / 100.0f;
	ACT_MOVEMENT(a)[0] *= scale;
	ACT_MOVEMENT(a)[2] *= scale;
}

static void blow_check(u8 *c, u8 *a);

static void run_speed_boost(u8 *c, u8 *a)
{
	Boost *b = &g_boosts[index_of(c)];
	if (!boosted(b)) return;
	for (int i = 0; i < PARTS; i++)
		if (b->ticks[i]) b->ticks[i]--;
	if (CHR_FLAGS(c) & CHR_DEAD) return;
	speed_up_overlay(b, a);
	speed_up_reload_wait(b, c);
	u8 *anim = ACT_ANIMATION(a);
	if (anim && b->ticks[PART_SLIDE] && sliding(anim) && !ACT_AIR_FRAMES(a)) {
		slide_further(b, a);
		return;
	}
	int part = body_part(b, anim);
	if (!b->ticks[part]) return;
	if (b->body_progress < 200) b->body_progress += b->percent[part];
	if (b->body_progress < 100 || !can_skip_ahead(c, a)) return;
	b->body_progress -= 100;
	run_extra_frame(c, a);
	blow_check(c, a);
}

typedef struct {
	float gravity, floor, accel;
	u16 accel_until;
} Air;

static float flight(const Air *air, float first, float v, float accel, int held, float *ticks)
{
	float y = first, top = first;
	*ticks = 0;
	for (int t = 0; t < FLIGHT_TICKS_MAX; t++) {
		if (held && t + 2 < air->accel_until) v += accel;
		float before = y;
		y += v;
		v -= air->gravity;
		if (v < air->floor) v = air->floor;
		if (y > top) top = y;
		if (y <= 0.0f && before > 0.0f) {
			*ticks = (float)(t + 1) + before / (before - y);
			break;
		}
	}
	return top;
}

static float solve_launch(const Air *air, float v0, float target)
{
	float low = 1.0f, high = 4.0f, ticks;
	for (int i = 0; i < SOLVE_STEPS; i++) {
		float mid = (low + high) * 0.5f;
		if (flight(air, v0, mid * v0 - air->gravity, air->accel, 0, &ticks) < target) low = mid;
		else high = mid;
	}
	return (low + high) * 0.5f;
}

static float solve_accel(const Air *air, float v0, float launch, float target)
{
	float low = 0.0f, high = 8.0f, ticks;
	for (int i = 0; i < SOLVE_STEPS; i++) {
		float mid = (low + high) * 0.5f;
		if (flight(air, v0, launch * v0 - air->gravity, air->accel * mid, 1, &ticks) < target) low = mid;
		else high = mid;
	}
	return (low + high) * 0.5f;
}

static int jump_starts(Boost *b, u8 *c, u8 *a)
{
	return b->ticks[PART_JUMP] && !(CHR_FLAGS(c) & CHR_DEAD) && !ACT_AIR_FRAMES(a) && ACT_JUMP_REQUESTS(a)[0] &&
	       ACT_JUMP_BUILT(a) && !ACT_CARRIED_TICKS(a);
}

static void jump_higher(Boost *b, u8 *c, u8 *a)
{
	u8 *k = CHR_CLASS(c);
	float *v = ACT_AIR_VELOCITY(a);
	if (!k || ACT_AIR_FRAMES(a) != 2 || !(ACT_AIR_FLAGS(a) & AIR_JUMPED)) return;
	Air air = { AIR_JUMP_GRAVITY(k), AIR_MAX_VELOCITY(k), AIR_JUMP_ACCEL(k), AIR_JUMP_ACCEL_FRAMES(k) };
	float v0 = v[1] + air.gravity, scale = 1.0f + (float)b->percent[PART_JUMP] / 100.0f, ticks, boosted_ticks;
	if (v0 <= 0.0f || air.gravity <= 0.0f) return;
	float tap = flight(&air, v0, v[1], air.accel, 0, &ticks);
	float held = flight(&air, v0, v[1], air.accel, 1, &ticks);
	float launch = solve_launch(&air, v0, tap * scale);
	float accel = air.accel > 0.0f ? solve_accel(&air, v0, launch, held * scale) : 1.0f;
	flight(&air, v0, launch * v0 - air.gravity, air.accel * accel, 1, &boosted_ticks);
	float across = boosted_ticks > 0.0f && ticks > 0.0f ? scale * ticks / boosted_ticks : 1.0f;
	v[0] *= across;
	v[2] *= across;
	v[1] += (launch - 1.0f) * v0;
	b->jumping = 1;
	b->jump_accel_scale = accel;
	b->jump_vy = v[1];
}

static void hold_jump_higher(Boost *b, u8 *c, u8 *a)
{
	u8 *k = CHR_CLASS(c);
	float *v = ACT_AIR_VELOCITY(a);
	if (!b->jumping || !k || !ACT_AIR_FRAMES(a)) return;
	float added = v[1] - b->jump_vy, accel = AIR_JUMP_ACCEL(k);
	if (added > 0.0f && added <= accel * 1.01f) v[1] += (b->jump_accel_scale - 1.0f) * added;
}

static void follow_jump(Boost *b, u8 *a)
{
	if (!b->jumping) return;
	if (!ACT_AIR_FRAMES(a)) b->jumping = 0;
	else b->jump_vy = ACT_AIR_VELOCITY(a)[1];
}

static void ONI_FC run_character_frame(u8 *c)
{
	int i = index_of(c);
	u8 *a = active_of(c);
	Boost *b = a && i >= 0 && i < CHARACTERS_MAX ? &g_boosts[i] : 0;
	int jumps = b && jump_starts(b, c, a);
	if (b) hold_jump_higher(b, c, a);
	ONrCharacterFrame(c);
	a = active_of(c);
	if (!a || i < 0 || i >= CHARACTERS_MAX) return;
	b = &g_boosts[i];
	if (jumps) jump_higher(b, c, a);
	follow_jump(b, a);
	blow_check(c, a);
	run_speed_boost(c, a);
}

static float square_root(float x) { float r; __asm__("fsqrt" : "=t"(r) : "0"(x)); return r; }

static void to_local(const Furniture *f, const float *p, float *local)
{
	float dx = p[0] - f->position[0], dz = p[2] - f->position[2];
	local[0] = dx * f->cos_yaw - dz * f->sin_yaw;
	local[1] = p[1] - f->position[1];
	local[2] = dx * f->sin_yaw + dz * f->cos_yaw;
}

static void box_add(Furniture *f, const float *p)
{
	float local[3];
	to_local(f, p, local);
	for (int k = 0; k < 3; k++) {
		if (local[k] < f->low[k]) f->low[k] = local[k];
		if (local[k] > f->high[k]) f->high[k] = local[k];
	}
}

static void mark_point(u8 *marks, u32 index) { marks[index >> 3] |= (u8)(1 << (index & 7)); }
static void unmark_point(u8 *marks, u32 index) { marks[index >> 3] &= (u8)~(1 << (index & 7)); }
static int point_marked(const u8 *marks, u32 index) { return marks[index >> 3] >> (index & 7) & 1; }
static int quad_corners(const u8 *q) { return QUAD_FLAGS(q) & QUAD_TRIANGLE ? 3 : 4; }

static int furniture_with_id(u32 id)
{
	for (int i = 0; i < g_furniture_count; i++)
		if (g_furniture[i].id == id) return i;
	return -1;
}

static int furniture_owning(const u8 *q)
{
	u32 owner = QUAD_OWNER(q);
	return owner >> 24 == FURNITURE_OWNER >> 24 ? furniture_with_id(owner & 0xffffff) : -1;
}

static const char *furniture_class(const Furniture *f)
{
	for (int h = 0; h < g_furniture_handler_count; h++)
		if (f->handlers >> h & 1) return g_furniture_handlers[h].furniture;
	return "furniture";
}

static u8 ONI_FC note_furniture(u8 *obj, u32 unused)
{
	u32 handlers = 0;
	for (int h = 0; h < g_furniture_handler_count; h++)
		if (same(FURN_CLASS(obj), g_furniture_handlers[h].furniture)) handlers |= 1u << h;
	if (!handlers) return 1;
	if (g_furniture_count >= FURNITURE_MAX) return 0;
	Furniture *f = &g_furniture[g_furniture_count++];
	float yaw = OBJ_ROTATION(obj)[1] * 0.017453292f;
	memset(f, 0, sizeof *f);
	f->id = OBJ_ID(obj);
	f->handlers = handlers;
	memcpy(f->position, OBJ_POSITION(obj), sizeof f->position);
	f->cos_yaw = cosine(yaw);
	f->sin_yaw = sine(yaw);
	f->blow[0] = f->cos_yaw;
	f->blow[1] = -f->sin_yaw;
	for (int k = 0; k < 3; k++) {
		f->low[k] = 1e30f;
		f->high[k] = -1e30f;
	}
	return 1;
}

static void measure_furniture(u8 *quads, const float *points, u32 point_count)
{
	u32 marked = point_count < POINTS_MARKED ? point_count : POINTS_MARKED;
	memset(g_furniture_marks, 0, (marked + 7) / 8);
	memset(g_other_marks, 0, (marked + 7) / 8);
	for (u32 i = 0; i < QUADS_COUNT(quads); i++) {
		u8 *q = QUADS_DATA(quads) + i * QUAD_SIZE;
		int owner = furniture_owning(q);
		for (int k = 0; k < quad_corners(q); k++) {
			u32 index = ((u32 *)q)[k];
			if (index >= point_count) continue;
			if (owner >= 0) box_add(&g_furniture[owner], points + index * 3);
			if (index < marked) mark_point(owner >= 0 ? g_furniture_marks : g_other_marks, index);
		}
	}
}

static void list_shaken_points(int i, u8 *quads, u32 point_count)
{
	Furniture *f = &g_furniture[i];
	u32 marked = point_count < POINTS_MARKED ? point_count : POINTS_MARKED;
	f->first_point = (u16)g_shake_point_count;
	for (u32 n = 0; n < QUADS_COUNT(quads); n++) {
		u8 *q = QUADS_DATA(quads) + n * QUAD_SIZE;
		if (furniture_owning(q) != i) continue;
		for (int k = 0; k < quad_corners(q); k++) {
			u32 index = ((u32 *)q)[k];
			if (index >= marked || !point_marked(g_furniture_marks, index) || point_marked(g_other_marks, index)) continue;
			if (g_shake_point_count >= SHAKE_POINTS_MAX) break;
			g_shake_points[g_shake_point_count++] = index;
			unmark_point(g_furniture_marks, index);
		}
	}
	f->point_count = (u16)(g_shake_point_count - f->first_point);
}

static void find_furniture(void)
{
	u8 *level = GS_LEVEL(ONgGameState);
	u8 *env = level ? LEVEL_AKEV(level) : 0;
	g_furniture_found = 1;
	g_furniture_count = 0;
	g_shake_point_count = 0;
	if (!env || !AKEV_POINTS(env) || !AKEV_QUADS(env)) return;
	OBJrObjectType_Visit(TAG_FURN, note_furniture, 0);
	u8 *quads = AKEV_QUADS(env);
	u32 point_count = POINTS_COUNT(AKEV_POINTS(env));
	measure_furniture(quads, POINTS_DATA(AKEV_POINTS(env)), point_count);
	int kept = 0;
	for (int i = 0; i < g_furniture_count; i++) {
		Furniture *f = &g_furniture[i];
		if (f->low[0] > f->high[0]) log_msg("mods: %s #%u owns no level faces: blows don't reach it", furniture_class(f), f->id);
		else g_furniture[kept++] = *f;
	}
	g_furniture_count = kept;
	for (int i = 0; i < g_furniture_count; i++) {
		Furniture *f = &g_furniture[i];
		list_shaken_points(i, quads, point_count);
		log_msg("mods: %s #%u at %d %d %d, %d x %d x %d, %u points shake", furniture_class(f), f->id, (int)f->position[0],
		        (int)f->position[1], (int)f->position[2], (int)(f->high[0] - f->low[0]), (int)(f->high[1] - f->low[1]),
		        (int)(f->high[2] - f->low[2]), f->point_count);
	}
}

static int point_near_box(const Furniture *f, const float *p)
{
	float local[3];
	to_local(f, p, local);
	for (int k = 0; k < 3; k++)
		if (local[k] < f->low[k] - HIT_MARGIN || local[k] > f->high[k] + HIT_MARGIN) return 0;
	return 1;
}

static int segment_enters_box(const Furniture *f, const float *from, const float *to, float *entry)
{
	float a[3], b[3], t0 = 0, t1 = 1;
	to_local(f, from, a);
	to_local(f, to, b);
	for (int k = 0; k < 3; k++) {
		float lo = f->low[k] - HIT_MARGIN, hi = f->high[k] + HIT_MARGIN, d = b[k] - a[k];
		if (d == 0) {
			if (a[k] < lo || a[k] > hi) return 0;
			continue;
		}
		float u = (lo - a[k]) / d, v = (hi - a[k]) / d;
		if (u > v) { float s = u; u = v; v = s; }
		if (u > t0) t0 = u;
		if (v < t1) t1 = v;
		if (t0 > t1) return 0;
	}
	*entry = t0;
	return 1;
}

static void land_blow(u8 *c, int i, const float *hit, int forward_kick)
{
	Furniture *f = &g_furniture[i];
	float from[3] = { CHR_POSITION(c)[0], hit[1], CHR_POSITION(c)[2] }, at[3], entry;
	float dx = hit[0] - from[0], dz = hit[2] - from[2], length = square_root(dx * dx + dz * dz);
	memcpy(at, from, sizeof at);
	if (length > 0.001f) {
		f->blow[0] = dx / length;
		f->blow[1] = dz / length;
		if (segment_enters_box(f, from, hit, &entry) && entry * length > DROP_BACK) {
			at[0] = from[0] + f->blow[0] * (entry * length - DROP_BACK);
			at[2] = from[2] + f->blow[1] * (entry * length - DROP_BACK);
		}
	}
	log_msg("mods: %s hit %s #%u%s (tick %u)", (const char *)c + 0x14, furniture_class(f), f->id,
	        forward_kick ? " with a forward kick" : "", GS_TICK(ONgGameState));
	for (int h = 0; h < g_furniture_handler_count; h++)
		if (f->handlers >> h & 1 && (forward_kick || !g_furniture_handlers[h].forward_kicks_only))
			queue_call(CALL_FURNITURE, h, c, f->id, 0, at);
}

static int blow_lands(u8 *c, u8 *a, u32 parts, int forward_kick)
{
	for (int p = 0; p < BODY_PARTS; p++) {
		if (!(parts >> p & 1)) continue;
		const float *at = ACT_PART_POSITION(a, p);
		for (int i = 0; i < g_furniture_count; i++)
			if (point_near_box(&g_furniture[i], at)) {
				land_blow(c, i, at, forward_kick);
				return 1;
			}
	}
	return 0;
}

static void blow_check(u8 *c, u8 *a)
{
	BlowWatch *w = &g_blow_watch[index_of(c)];
	u8 *anim = ACT_ANIMATION(a);
	u16 frame = ACT_ANIM_FRAME(a);
	if (anim != w->animation || frame < w->frame) w->landed = 0;
	w->animation = anim;
	w->frame = frame;
	if (!anim || !g_furniture_handler_count || !TRAM_ATTACKS(anim) || !TRAM_ATTACK_COUNT(anim)) return;
	if (!g_furniture_found) find_furniture();
	u8 *k = TRAM_ATTACKS(anim);
	int forward_kick = TRAM_TYPE(anim) == ANIM_KICK_FORWARD;
	for (int i = 0; i < TRAM_ATTACK_COUNT(anim) && i < ATTACKS_WATCHED; i++, k += ATTACK_SIZE) {
		if ((w->landed >> i & 1) || frame < ATTACK_FIRST_FRAME(k) || frame > ATTACK_LAST_FRAME(k)) continue;
		if (blow_lands(c, a, ATTACK_PARTS(k), forward_kick)) w->landed |= (u8)(1 << i);
	}
}

static float shake_offset(const Furniture *f, u32 tick)
{
	u32 t = tick - f->shake_tick;
	if (!f->shake_ticks || t >= f->shake_ticks) return 0;
	float fade = 1.0f - (float)t / (float)f->shake_ticks;
	return f->shake_distance * fade * sine((float)(t + 1) * SHAKE_RADIANS_PER_TICK);
}

static u32 move_shaken_points(float *points, u32 point_count)
{
	u32 tick = GS_TICK(ONgGameState), moved = 0;
	for (int i = 0; i < g_furniture_count; i++) {
		Furniture *f = &g_furniture[i];
		float d = shake_offset(f, tick);
		if (d == 0) continue;
		for (int k = f->first_point; k < f->first_point + f->point_count; k++) {
			if (g_shake_points[k] >= point_count) continue;
			float *p = points + g_shake_points[k] * 3;
			memcpy(g_shake_saved[k], p, sizeof g_shake_saved[k]);
			p[0] += f->blow[0] * d;
			p[2] += f->blow[1] * d;
		}
		moved |= 1u << i;
	}
	return moved;
}

static void restore_shaken_points(float *points, u32 point_count, u32 moved)
{
	for (int i = 0; i < g_furniture_count; i++) {
		if (!(moved >> i & 1)) continue;
		Furniture *f = &g_furniture[i];
		for (int k = f->first_point; k < f->first_point + f->point_count; k++)
			if (g_shake_points[k] < point_count) memcpy(points + g_shake_points[k] * 3, g_shake_saved[k], sizeof g_shake_saved[k]);
	}
}

static void draw_game_with_shakes(void)
{
	u8 *level = ONgGameState && g_furniture_found ? GS_LEVEL(ONgGameState) : 0;
	u8 *env = level ? LEVEL_AKEV(level) : 0;
	u8 *point_array = env ? AKEV_POINTS(env) : 0;
	float *points = point_array ? POINTS_DATA(point_array) : 0;
	u32 point_count = point_array ? POINTS_COUNT(point_array) : 0;
	u32 moved = points ? move_shaken_points(points, point_count) : 0;
	ONrGameState_Display();
	if (moved) restore_shaken_points(points, point_count, moved);
}

static u8 *drop_item(u32 type, u32 amount, const float *at)
{
	memset(g_dropper, 0, sizeof g_dropper);
	memcpy(g_dropper + 0x160, at, 12);
	return WPrPowerupDrop(type, amount, g_dropper, 0);
}

static u32 stock_amount(u32 type)
{
	return type == 3 ? 100 : type == 4 ? 1800 : 1;
}

static float float_arg(const BslValue *v)
{
	float f;
	if (v->type == BSL_FLOAT) memcpy(&f, &v->val, 4);
	else f = (float)(int)v->val;
	return f;
}

static void answer_bool(BslValue *ret, int yes)
{
	if (!ret) return;
	ret->type = BSL_BOOL;
	ret->val = yes != 0;
}

static void answer_int(BslValue *ret, int value)
{
	if (!ret) return;
	ret->type = BSL_INT;
	ret->val = (u32)value;
}

static u16 ONI_FC cmd_item_add(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	if (n < 3 || !changes_allowed("ark_item_add")) return 0;
	const char *name = (const char *)args[0].val;
	int i = item_named(name);
	if (i < 0) {
		if (g_item_count >= ITEMS_MAX) {
			log_msg("mods: ark_item_add %s: no room (%d items at most)", name, ITEMS_MAX);
			return 0;
		}
		i = g_item_count++;
	}
	str_cpy(g_items[i].name, NAME_MAX, name);
	str_cpy(g_items[i].model, FUNCTION_MAX, (const char *)args[1].val);
	str_cpy(g_items[i].on_pickup, FUNCTION_MAX, (const char *)args[2].val);
	refresh_prompt_names();
	log_msg("mods: item %s (model %s, %s when picked up)", g_items[i].name, g_items[i].model, g_items[i].on_pickup);
	return 0;
}

static u16 ONI_FC cmd_item_added(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	answer_bool(ret, n >= 1 && item_named((const char *)args[0].val) >= 0);
	return 0;
}

static u16 ONI_FC cmd_item_drop(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	if (n < 4 || !ONgGameState || !changes_allowed("ark_item_drop")) return 0;
	const char *name = (const char *)args[0].val;
	float at[3] = { float_arg(&args[1]), float_arg(&args[2]), float_arg(&args[3]) };
	int i = item_named(name), stock = stock_type_named(name);
	if (i < 0 && stock < 0) {
		log_msg("mods: ark_item_drop: no item %s", name);
		return 0;
	}
	if (!drop_item(i >= 0 ? (u32)(STOCK_POWERUPS + i) : (u32)stock, i >= 0 ? 1 : stock_amount(stock), at))
		log_msg("mods: ark_item_drop %s failed", name);
	return 0;
}

static u16 ONI_FC cmd_on_pickup(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	if (n < 1 || !changes_allowed("ark_on_pickup")) return 0;
	if (g_pickup_handler_count >= HANDLERS_MAX) return 0;
	str_cpy(g_pickup_handlers[g_pickup_handler_count++], FUNCTION_MAX, (const char *)args[0].val);
	log_msg("mods: %s runs after every pickup", (const char *)args[0].val);
	return 0;
}

static void add_furniture_handler(u32 n, BslValue *args, u8 forward_kicks_only, const char *command)
{
	if (n < 2 || !changes_allowed(command) || g_furniture_handler_count >= HANDLERS_MAX) return;
	FurnitureHandler *h = &g_furniture_handlers[g_furniture_handler_count++];
	str_cpy(h->furniture, NAME_MAX, (const char *)args[0].val);
	str_cpy(h->function, FUNCTION_MAX, (const char *)args[1].val);
	h->forward_kicks_only = forward_kicks_only;
	g_furniture_found = 0;
	log_msg("mods: %s runs when %s lands on %s", h->function, forward_kicks_only ? "a forward kick" : "a punch or kick", h->furniture);
}

static u16 ONI_FC cmd_on_kick(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	add_furniture_handler(n, args, 1, "ark_on_kick");
	return 0;
}

static u16 ONI_FC cmd_on_hit(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	add_furniture_handler(n, args, 0, "ark_on_hit");
	return 0;
}

static u16 ONI_FC cmd_furniture_shake(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	if (n < 3 || !ONgGameState || !changes_allowed("ark_furniture_shake")) return 0;
	if (!g_furniture_found) find_furniture();
	int i = furniture_with_id(args[0].val);
	if (i < 0) {
		log_msg("mods: ark_furniture_shake: furniture #%u has no ark_on_hit or ark_on_kick function", args[0].val);
		return 0;
	}
	float distance = float_arg(&args[1]), ticks_wanted = float_arg(&args[2]) * TICKS_PER_SECOND;
	Furniture *f = &g_furniture[i];
	f->shake_distance = distance < 0 ? 0 : distance > SHAKE_DISTANCE_MAX ? SHAKE_DISTANCE_MAX : distance;
	f->shake_ticks = ticks_wanted < 0 ? 0 : ticks_wanted > SHAKE_TICKS_MAX ? SHAKE_TICKS_MAX : (u16)ticks_wanted;
	f->shake_tick = GS_TICK(ONgGameState);
	return 0;
}

static u32 mix(u32 x)
{
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	return x ^ (x >> 16);
}

static u16 ONI_FC cmd_random(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	int range = n >= 1 ? (int)args[0].val : 0;
	if (range <= 0 || !ONgGameState || !bsl_tick_change_ok()) {
		answer_int(ret, 0);
		return 0;
	}
	u32 tick = GS_TICK(ONgGameState);
	if (tick != g_random_tick) {
		g_random_tick = tick;
		g_random_calls = 0;
	}
	u32 roll = mix(players_spawn_seed() ^ mix(tick * 0x9e3779b9u + g_random_calls++));
	answer_int(ret, (int)(roll % (u32)range));
	return 0;
}

static int mod_mutator_named(const char *id)
{
	for (int i = 0; i < g_mod_mutator_count; i++)
		if (same(id, g_mod_mutators[i].id)) return i;
	return -1;
}

static u16 ONI_FC cmd_mutator_add(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	if (n >= 1 && mod_mutator_named((const char *)args[0].val) < 0)
		log_msg("mods: ark_mutator_add %s: not in a global script's text, so not on the Mutators list", (const char *)args[0].val);
	return 0;
}

static u16 ONI_FC cmd_mutator_on(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	int i = n >= 1 ? mod_mutator_named((const char *)args[0].val) : -1;
	answer_bool(ret, i >= 0 && net_mutator(NET_MUT_MOD(i)));
	return 0;
}

static u16 ONI_FC cmd_chr_heal(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	if (n < 2 || !changes_allowed("ark_chr_heal")) return 0;
	u8 *c = character_at((int)args[0].val);
	int amount = (int)args[1].val;
	if (!c || (CHR_FLAGS(c) & CHR_DEAD) || amount <= 0) return 0;
	u32 limit = (u32)((float)CHR_MAX_HEALTH(c) * SETTINGS_BOOSTED_HEALTH + 0.5f);
	u32 health = CHR_HEALTH(c) + (u32)amount;
	if (health > limit) health = limit;
	if (health > CHR_HEALTH(c)) CHR_HEALTH(c) = health;
	return 0;
}

static u16 ONI_FC cmd_chr_give(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	if (n < 3 || !changes_allowed("ark_chr_give")) return 0;
	u8 *c = character_at((int)args[0].val);
	int type = stock_type_named((const char *)args[1].val), amount = (int)args[2].val;
	if (!c || (CHR_FLAGS(c) & CHR_DEAD) || type < 0 || amount <= 0) return 0;
	WPrPowerupGive(c, (u32)type, (u32)amount, 1, 0);
	return 0;
}

static int part_named(const char *name)
{
	static const char *const names[PARTS] = { "move", "attack", "reload", "holster", "slide", "getup", "jump", "pickup" };
	for (int i = 0; i < PARTS; i++)
		if (same(name, names[i])) return i;
	return -1;
}

static u16 ONI_FC cmd_chr_speed(void *where, u32 n, BslValue *args, u32 *ticks, u8 *stall, BslValue *ret)
{
	if (n < 4 || !changes_allowed("ark_chr_speed")) return 0;
	u8 *c = character_at((int)args[0].val);
	int part = part_named((const char *)args[1].val), percent = (int)args[2].val;
	float seconds = float_arg(&args[3]);
	if (!c || part < 0 || percent < 0 || percent > 100 || seconds < 0) return 0;
	Boost *b = &g_boosts[index_of(c)];
	b->percent[part] = (u8)percent;
	b->ticks[part] = (u16)(seconds * 60.0f + 0.5f);
	return 0;
}

static void reg(const char *name, const char *about, const char *spec, u32 returns, BslCommand f)
{
	u16 r = SLrCommandRegister(name, about, spec, returns, (void *)f);
	if (r) log_msg("mods: %s not registered (error %u)", name, r);
}

void mods_bsl_register(void)
{
	reg("ark_item_add", "adds an item picked up like a power-up: its model (M3GM) and the function run with the character's number",
	    "name:string model:string on_pickup:string", BSL_VOID, cmd_item_add);
	reg("ark_item_added", "the item was added by ark_item_add", "name:string", BSL_BOOL, cmd_item_added);
	reg("ark_item_drop", "drops an item at a point: an added one or ammo, cell, hypo, shield, invis, lsi",
	    "name:string x:float y:float z:float", BSL_VOID, cmd_item_drop);
	reg("ark_on_pickup", "runs a function (character, item, x, y, z) after any item is picked up", "function:string", BSL_VOID,
	    cmd_on_pickup);
	reg("ark_on_kick", "runs a function (character, furniture, x, y, z) when a forward kick lands on furniture of that class: x, y, z "
	    "is in front of it, on the kicker's side", "furniture:string function:string", BSL_VOID, cmd_on_kick);
	reg("ark_on_hit", "runs a function (character, furniture, x, y, z) when any punch or kick lands on furniture of that class: x, y, z "
	    "is in front of it, on the hitter's side", "furniture:string function:string", BSL_VOID, cmd_on_hit);
	reg("ark_furniture_shake", "shakes furniture that has an ark_on_hit or ark_on_kick function back and forth along the last blow, "
	    "fading out over the seconds (drawing only)", "furniture:int distance:float seconds:float", BSL_VOID, cmd_furniture_shake);
	reg("ark_random", "a number from 0 to range - 1, the same on every PC", "range:int", BSL_INT, cmd_random);
	reg("ark_mutator_add", "declares a mutator the Host page lists", "id:string name:string about:string", BSL_VOID, cmd_mutator_add);
	reg("ark_mutator_on", "the game has that mutator on", "id:string", BSL_BOOL, cmd_mutator_on);
	reg("ark_chr_heal", "heals a character, overhealing up to what a hypo allows", "character:int amount:int", BSL_VOID, cmd_chr_heal);
	reg("ark_chr_give", "gives a character a power-up: ammo, cell, hypo, shield (points), invis (ticks), lsi",
	    "character:int item:string amount:int", BSL_VOID, cmd_chr_give);
	reg("ark_chr_speed", "speeds a character's moves, attacks, reloads, holstering, getting up or pickups up by a percent for some "
	    "seconds, or makes slides go that much further and faster and jumps that much higher and further",
	    "character:int part:string{\"move\" | \"attack\" | \"reload\" | \"holster\" | \"slide\" | \"getup\" | \"jump\" | "
	    "\"pickup\"} percent:int seconds:float", BSL_VOID,
	    cmd_chr_speed);
	log_msg("mods: script commands registered (ark_item_*, ark_on_*, ark_random, ark_mutator_*, ark_chr_*, ark_furniture_shake)");
}

/* The global scripts in use: this PC's own (GLOBAL_DIR), or a host's while playing there (net.c
 * "Mods' scripts download": AE\\cache\\scripts-<hash>\\). g_global_dir is below AE and ends with '\\';
 * g_global_ref is the same folder below GameDataFolder, where Oni looks (GLOBAL_REF_MOV). */
static int g_global_ref_ok;             /* Oni reads g_global_ref (patch_global_ref) */
static char g_global_dir[96] = GLOBAL_DIR;
static char g_global_ref[96] = "IGMD\\global";

/* dir: a folder below AE that ends with '\\' (0: this PC's own again). The next level load reads
 * the scripts there (Oni's and read_mod_files). */
void mods_global_dir(const char *dir)
{
	u32 n;
	if (!dir || !dir[0] || str_len(dir) + 4 >= sizeof g_global_ref) {
		str_cpy(g_global_dir, sizeof g_global_dir, GLOBAL_DIR);
		str_cpy(g_global_ref, sizeof g_global_ref, "IGMD\\global");
	} else {
		str_cpy(g_global_dir, sizeof g_global_dir, dir);
		fmt(g_global_ref, "..\\%s", dir);
		n = str_len(g_global_ref);
		if (n && g_global_ref[n - 1] == '\\') g_global_ref[n - 1] = 0;
	}
	log_msg("mods: global scripts from %s", g_global_dir);
}

static int read_text(const char *path)
{
	HANDLE f = CreateFileA(path, 0x80000000u, 1, 0, 3, 0, 0);
	u32 got = 0;
	if (f == INVALID_HANDLE_VALUE) return 0;
	ReadFile(f, g_text, MOD_TEXT_MAX, &got, 0);
	CloseHandle(f);
	g_text[got] = 0;
	return 1;
}

static int is_name_char(char ch)
{
	return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
}

static const char *read_word(const char *s, char *out, unsigned size)
{
	unsigned n = 0;
	while (*s == ' ' || *s == '\t' || *s == ',' || *s == '(') s++;
	if (*s == '"') {
		for (s++; *s && *s != '"' && *s != '\n'; s++)
			if (n + 1 < size) out[n++] = *s;
		if (*s == '"') s++;
	} else
		for (; is_name_char(*s); s++)
			if (n + 1 < size) out[n++] = *s;
	out[n] = 0;
	return s;
}

static int line_is_comment(const char *text, const char *at)
{
	while (at > text && at[-1] != '\n') at--;
	while (*at == ' ' || *at == '\t') at++;
	return *at == '#';
}

static void read_mutators(const char *text)
{
	static const char key[] = "ark_mutator_add";
	for (const char *s = text; (s = find_text(s, key)); s += sizeof key - 1) {
		if (line_is_comment(text, s) || (s > text && is_name_char(s[-1])) || is_name_char(s[sizeof key - 1])) continue;
		ModMutator m;
		const char *p = read_word(s + sizeof key - 1, m.id, sizeof m.id);
		p = read_word(p, m.name, sizeof m.name);
		read_word(p, m.about, sizeof m.about);
		if (!m.id[0] || !m.name[0] || mod_mutator_named(m.id) >= 0 || g_mod_mutator_count >= MOD_MUTATORS_MAX) continue;
		int at = g_mod_mutator_count++;
		while (at > 0 && compare_names(g_mod_mutators[at - 1].id, m.id) > 0) {
			g_mod_mutators[at] = g_mod_mutators[at - 1];
			at--;
		}
		g_mod_mutators[at] = m;
	}
}

static void read_mod_file(const char *file)
{
	char path[MAX_PATH];
	ModFile *f = &g_mod_files[g_mod_file_count];
	unsigned n = 0;
	while (file[n] && file[n] != '.' && n + 1 < NAME_MAX) {
		f->stem[n] = file[n];
		n++;
	}
	f->stem[n] = 0;
	fmt(path, "%s%s", g_global_dir, file);
	if (!read_text(path)) return;
	fmt(f->main, "%s_main", f->stem);
	f->has_main = find_text(g_text, f->main) != 0;
	read_mutators(g_text);
	g_mod_file_count++;
}

static void sort_names(char names[][MAX_PATH], int n)
{
	for (int i = 1; i < n; i++)
		for (int j = i; j > 0 && compare_names(names[j - 1], names[j]) > 0; j--) {
			char t[MAX_PATH];
			str_cpy(t, MAX_PATH, names[j]);
			str_cpy(names[j], MAX_PATH, names[j - 1]);
			str_cpy(names[j - 1], MAX_PATH, t);
		}
}

static void read_mod_files(void)
{
	static char names[MOD_FILES_MAX][MAX_PATH];
	WIN32_FIND_DATAA fd;
	int n = 0;
	g_mod_file_count = g_mod_mutator_count = 0;
	char pattern[MAX_PATH];
	HANDLE h;
	fmt(pattern, "%s*.bsl", g_global_dir);
	h = FindFirstFileA(pattern, &fd);
	if (h == INVALID_HANDLE_VALUE) return;
	do
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && n < MOD_FILES_MAX) str_cpy(names[n++], MAX_PATH, fd.cFileName);
	while (FindNextFileA(h, &fd));
	FindClose(h);
	sort_names(names, n);
	for (int i = 0; i < n; i++) read_mod_file(names[i]);
	for (int i = 0; i < g_mod_file_count; i++)
		log_msg("mods: global script %s.bsl%s", g_mod_files[i].stem, g_mod_files[i].has_main ? ", main function run at every level" : "");
	for (int i = 0; i < g_mod_mutator_count; i++)
		log_msg("mods: mutator %s \"%s\": %s", g_mod_mutators[i].id, g_mod_mutators[i].name, g_mod_mutators[i].about);
}

int mods_mutator_count(void) { return g_mod_mutator_count; }
const char *mods_mutator_id(int i) { return i >= 0 && i < g_mod_mutator_count ? g_mod_mutators[i].id : ""; }
const char *mods_mutator_name(int i) { return i >= 0 && i < g_mod_mutator_count ? g_mod_mutators[i].name : "a mod's mutator"; }
const char *mods_mutator_about(int i) { return i >= 0 && i < g_mod_mutator_count ? g_mod_mutators[i].about : ""; }

static u16 ONI_FC run_level_main(const char *name, u32 count, BslValue *args, u32 a, u32 b)
{
	u16 r = SLrScriptCall(name, count, args, a, b);
	for (int i = 0; i < g_mod_file_count; i++)
		if (g_mod_files[i].has_main) call_script(g_mod_files[i].main, 0, 0);
	return r;
}

void mods_level_begin(void)
{
	if (g_bsl_calls) {
		u32 subheaps, used = bsl_heap_used(&subheaps);
		log_msg("mods: the last level's %u script calls left %u bytes of BSL's heap in use (%u contexts freed, %u waiting in "
		        "BSL's scheduler, %u parameter and local symbols freed); now %u bytes in %u subheaps of 1 MB", g_bsl_calls,
		        g_bsl_kept, g_bsl_freed, g_bsl_waiting, g_bsl_symbols_freed, used, subheaps);
	}
	g_bsl_calls = g_bsl_kept = g_bsl_kept_logs = g_bsl_freed = g_bsl_waiting = g_bsl_high = g_bsl_symbols_freed = 0;
	g_item_count = 0;
	g_pickup_handler_count = 0;
	g_furniture_handler_count = 0;
	g_furniture_count = 0;
	g_furniture_found = 0;
	g_shake_point_count = 0;
	g_pending_count = 0;
	g_random_tick = g_random_calls = 0;
	g_picking = 0;
	memset(g_boosts, 0, sizeof g_boosts);
	memset(g_blow_watch, 0, sizeof g_blow_watch);
	refresh_prompt_names();
	read_mod_files();
}

void mods_tick(void)
{
	if (g_pending_count) run_pending_calls();
}

static int patch_jump(u32 at, const u8 *expected, u32 n, void *to)
{
	u8 code[5] = { 0xe9 };
	u32 rel = (u32)to - (at + 5);
	if (!code_matches(at, expected, n)) {
		log_msg("mods: 0x%x changed, not patched", at);
		return 0;
	}
	memcpy(code + 1, &rel, 4);
	patch_write(at, code, 5);
	return 1;
}

static int patch_global_ref(void)
{
	u8 stock[5] = { 0xba };
	u32 stock_ref = GLOBAL_REF_STOCK, ref = (u32)g_global_ref;
	memcpy(stock + 1, &stock_ref, 4);
	if (!code_matches(GLOBAL_REF_MOV, stock, sizeof stock)) {
		log_msg("mods: 0x%x changed, not patched: a host's global scripts can't be used here", GLOBAL_REF_MOV);
		return 0;
	}
	patch_write(GLOBAL_REF_MOV + 1, &ref, 4);
	return 1;
}

int mods_global_dir_ok(void) { return g_global_ref_ok; }

static int patch_table_read(void)
{
	static const u8 stock[] = { 0x8b, 0x0c, 0x8d, 0xf8, 0x88, 0x55, 0x00 };
	u32 table = (u32)g_prompt_names;
	if (!code_matches(PROMPT_NAME_TABLE_READ, stock, sizeof stock)) {
		log_msg("mods: 0x%x changed, not patched", PROMPT_NAME_TABLE_READ);
		return 0;
	}
	patch_write(PROMPT_NAME_TABLE_READ + 3, &table, 4);
	return 1;
}

void mods_install(void)
{
	static const u8 set_type_start[] = { 0x56, 0x57, 0x8d, 0x41, 0x20 };
	int ok = 1;
	refresh_prompt_names();
	read_mod_files();
	g_global_ref_ok = patch_global_ref();
	ok &= g_global_ref_ok;
	ok &= patch_table_read();
	ok &= patch_byte(RECEIVABLE_TYPE_JUMP + 1, 0x6d, 0x68);
	ok &= patch_byte(GLOBAL_FAILURE_RETURN, 0x74, 0xeb);
	ok &= patch_jump(SET_TYPE_ENTRY, set_type_start, sizeof set_type_start, set_powerup_type);
	ok &= patch_call(CALL_FIND_TO_PICK, (u32)WPrPowerupFind, (u32)find_powerup_to_pick);
	ok &= patch_call(CALL_PICKUP_POWERUP, (u32)ONrPickupPowerup, (u32)pick_up_powerup);
	ok &= patch_call(CALL_GIVE_ON_PICK, (u32)WPrPowerupGive, (u32)give_picked_powerup);
	ok &= patch_call(CALL_GIVE_IN_PICKUP, (u32)WPrPowerupGive, (u32)give_picked_powerup);
	ok &= patch_call(CALL_PICK_WEAPON_ANIMATED, (u32)ONrPickupWeapon, (u32)pick_up_weapon);
	ok &= patch_call(CALL_PICK_WEAPON_AT_ONCE, (u32)ONrPickupWeapon, (u32)pick_up_weapon);
	ok &= patch_call(CALL_PICK_WEAPON_AI, (u32)ONrPickupWeapon, (u32)pick_up_weapon);
	ok &= patch_call(CALL_CHARACTER_FRAME, (u32)ONrCharacterFrame, (u32)run_character_frame);
	ok &= patch_call(CALL_SPEECH_UPDATE, (u32)ONrSpeechUpdate, (u32)update_speech_unless_extra);
	ok &= patch_call(CALL_INVENTORY_UPDATE, (u32)WPrInventoryUpdate, (u32)update_inventory_unless_extra);
	ok &= patch_call(CALL_SHIELD_UPDATE, (u32)ONrShieldUpdate, (u32)update_shield_unless_extra);
	ok &= patch_call(CALL_CLOAK_UPDATE, (u32)ONrCloakUpdate, (u32)update_cloak_unless_extra);
	ok &= patch_call(CALL_LEVEL_MAIN, (u32)SLrScriptCall, (u32)run_level_main);
	ok &= patch_call(CALL_GAME_DISPLAY, (u32)ONrGameState_Display, (u32)draw_game_with_shakes);
	if (bsl_symbols_install())
		log_msg("mods: in network games BSL frees a script function's parameters and locals when its slot is used again or its "
		        "context goes (single player: as Oni)");
	else ok = 0;
	log_msg(ok ? "mods: items, pickups, blows on furniture, shakes and speed boosts for global scripts installed"
	           : "mods: some patches failed (see above): global scripts' items may misbehave");
}
