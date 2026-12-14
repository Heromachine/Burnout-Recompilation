/**
 * Burnout's front end, as the host sees it.
 *
 * The menus are data: a descriptor per screen (title string id, row array, row
 * count, cursor, and init/tick/accept callbacks) and a stack of them. Facts
 * below were read from default.xbe in Ghidra (Burnout-Ghidra) and checked at
 * runtime with XBOXRECOMP_MENU_TRACE; addresses are guest VAs.
 *
 *   0x0079D570  int     menu stack depth (1 = the bottom screen)
 *   0x0079D54C  desc*[] the stack: entry [depth] is the screen on top
 *   0x001B6698  desc*[] every screen, by the index a row's target names
 *   0x00748054  int     language index
 *   0x00748058  char**[] string table per language: table[id] is a label
 *
 * Descriptor (0x80 bytes):         Row (100 bytes):
 *   +0x00 title string id            +0x00 type (0 a plain row that opens a screen)
 *   +0x04 row array                  +0x45 explicit row below, char (-1: none)
 *   +0x08 row count                  +0x48 flags (1 can focus, 2 focused, 8 disabled,
 *   +0x30 cursor (row index)                0x10 skipped by the cursor)
 *   +0x34 init(desc, 0)              +0x4C label string id
 *   +0x38 tick(desc, 0): 0 skips     +0x58 target: screen index to open on accept
 *         this tick's input          +0x5C callback(row, event): 3 asks whether
 *   +0x3C accept()                         the cursor may land, 4 is accept
 *
 * sub_000DD1D3 runs the top screen every frame: tick first, then the pad edges
 * (sub_000DC262/DC382 cursor up/down, DCFAB accept, DCB87 back).
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/* Engine headers before recomp_funcs.h: its register aliases (eax, esp, ...)
 * must not be in force while the Windows headers are parsed. */
#include "xinput_xbox.h"
#include "xbox_memory_layout.h"
#include "d3d8_mods.h"
#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_funcs.h"

typedef void (*recomp_func_t)(void);

#define FE_STACK_DEPTH  0x0079D570u
#define FE_STACK        0x0079D54Cu
#define FE_SCREENS      0x001B6698u
#define FE_LANGUAGE     0x00748054u
#define FE_TABLES       0x00748058u
#define FE_ROW_SIZE     100u

#define GUEST_OK(va) ((va) >= 0x00010000u && (va) < 0x04000000u)

static uint32_t fe_top_screen(void)
{
    int32_t depth = (int32_t)MEM32(FE_STACK_DEPTH);
    return depth >= 1 && depth < 16 ? MEM32(FE_STACK + 4u * (uint32_t)depth) : 0;
}

/* The label for a string id in the current language, or "" */
static const char *fe_label(uint32_t id)
{
    uint32_t lang = MEM32(FE_LANGUAGE), table, s;
    if (lang > 6) return "";
    table = MEM32(FE_TABLES + 4u * lang);
    if (!GUEST_OK(table) || id > 0x400u) return "";
    s = MEM32(table + 4u * id);
    return GUEST_OK(s) ? (const char *)XBOX_PTR(s) : "";
}

/* ── XBOXRECOMP_MENU_TRACE=1: log each screen as it comes up ─────────── */

static void fe_trace_screen(uint32_t desc, int32_t depth)
{
    uint32_t rows = MEM32(desc + 4), n = MEM32(desc + 8), i;
    fprintf(stderr, "[MENU] depth %d screen %08X \"%s\" (title %X) rows %08X n %u cursor %d "
            "init %08X tick %08X accept %08X target-of-back %X\n",
            depth, desc, fe_label(MEM32(desc)), MEM32(desc), rows, n, (int32_t)MEM32(desc + 0x30),
            MEM32(desc + 0x34), MEM32(desc + 0x38), MEM32(desc + 0x3C), MEM32(desc + 0x18));
    for (i = 0; i < n && i < 48 && GUEST_OK(rows); i++) {
        uint32_t r = rows + i * FE_ROW_SIZE;
        fprintf(stderr, "[MENU]   row %2u type %2X flags %3X label %3X \"%s\" target %3X cb %08X below %d\n",
                i, MEM32(r), MEM32(r + 0x48), MEM32(r + 0x4C), fe_label(MEM32(r + 0x4C)),
                MEM32(r + 0x58), MEM32(r + 0x5C), (int)(int8_t)MEM8(r + 0x45));
    }
}

static void fe_trace_poll(void)
{
    static int on = -1;
    static uint32_t last;
    uint32_t top;
    if (on < 0) {
        const char *e = getenv("XBOXRECOMP_MENU_TRACE");
        on = e && *e == '1';
    }
    if (!on) return;
    top = fe_top_screen();
    if (top == last || !GUEST_OK(top)) return;
    last = top;
    fe_trace_screen(top, (int32_t)MEM32(FE_STACK_DEPTH));
}

/* ── The Mods row ────────────────────────────────────────────────────────
 *
 * Mods is a fifth row of the title screen's Options (under Load / Save) and a
 * third of the pause menu's, drawn by the game as one of its own rows. Three
 * things make that possible without touching the lifted code:
 *
 *  - Its label. Every language's string table is copied with one more entry,
 *    FE_MODS_LABEL = "Mods", and the copies replace the tables in the language
 *    slots, so ids below it read exactly what they did.
 *  - The row. The screen's rows are copied with the Mods row added, and the
 *    descriptor points at the copy. The row opens nothing itself (target 0);
 *    its callback is a host function, reached through a VA below that has no
 *    code, which on accept (event 4) opens the engine's page and returns 0, the
 *    answer that has the game play its own accept sound.
 *  - A tick. The screen had none; the host one returns 0 while the page is up,
 *    so the game sees no input (sub_000DD1D3 returns straight after it), and
 *    drives the page from the pad itself.
 *
 * The rows of both screens are built by static constructors at boot and the
 * language slots by sub_0007C883, so everything is put in place as soon as
 * those have run, before either screen first shows. The guest memory for it
 * is taken once, before the title starts (burnout_frontend_init): the
 * engine's guest heap has no lock, and later the title's threads use it. */

#define FE_OPTIONS          0x001B07C0u  /* title screen: Options (4 rows) */
#define FE_OPTIONS_ROWS     0x006BAC18u  /* its rows, as their constructor (sub_00113A87) left them */
#define FE_PAUSE_OPTIONS    0x001B03B8u  /* pause menu: Pause / Options (a header row, Audio, Controls) */
#define FE_PAUSE_ROWS       0x001BEB08u  /* its rows (constructor at 0x00115D10) */
#define FE_TABLE_ENTRIES    0x268u       /* ids in each language's table: (0x1A9C68 - 0x1A92C8) / 4 */
#define FE_MODS_LABEL       FE_TABLE_ENTRIES
#define FE_LANG_SLOTS       7            /* 0x748058..0x748070 */

/* No code at these: the RECOMP_ICALL that reaches one asks recomp_lookup_manual
 * first, and it answers with the host function. Inside the XBE header, below
 * 0x00400000 as the macro requires. */
#define FE_VA_MODS_ROW      0x00010FF0u  /* row callback(row, event) */
#define FE_VA_OPTIONS_TICK  0x00010FF4u  /* screen tick(desc, 0), both screens */

/* The game's menu sounds: sub_00077828 with eax = a sound, two layered each. */
extern void sub_00077828(void);
static const uint32_t k_sound_move[2] = { 0x001E47C0u, 0x001E4854u };
static const uint32_t k_sound_accept[2] = { 0x001E4A10u, 0x001E4AA4u };
static const uint32_t k_sound_back[2] = { 0x001E4C60u, 0x001E4CF4u };

static void fe_sound(const uint32_t sound[2])
{
    uint32_t saved_ebp = g_ebp;
    int i;
    for (i = 0; i < 2; i++) {
        eax = sound[i];
        PUSH32(esp, FE_VA_OPTIONS_TICK);   /* a return address; the callee pops it */
        sub_00077828();
    }
    g_ebp = saved_ebp;
}

static uint32_t g_mods_text;                        /* "Mods" */
static uint32_t g_table_copy[FE_LANG_SLOTS];        /* each slot's table, one id longer */
static uint32_t g_options_rows;                     /* Options' rows and Mods */
static uint32_t g_pause_rows;                       /* Pause / Options' rows and Mods */

/* Puts the copies in the language slots; again should the game refill them. */
static int fe_install_labels(void)
{
    int i;
    for (i = 0; i < FE_LANG_SLOTS; i++) {
        uint32_t t = MEM32(FE_TABLES + 4u * (uint32_t)i), copy = g_table_copy[i];
        if (!GUEST_OK(t))
            return 0;                  /* not filled yet */
        if (t == copy)
            continue;
        memcpy((void *)XBOX_PTR(copy), (const void *)XBOX_PTR(t), FE_TABLE_ENTRIES * 4);
        MEM32(copy + 4 * FE_MODS_LABEL) = g_mods_text;
        MEM32(FE_TABLES + 4u * (uint32_t)i) = copy;
    }
    return 1;
}

/* The rows of a screen with the Mods row after the last of them, in rows. */
static int fe_install_row(uint32_t desc, uint32_t orig_rows, uint32_t orig_count, uint32_t rows, uint32_t tick)
{
    uint32_t mods;
    if (MEM32(desc + 4) == rows)
        return 1;                      /* done before */
    if (MEM32(desc + 4) != orig_rows || MEM32(desc + 8) != orig_count)
        return 0;                      /* not the screen this was written for */
    memcpy((void *)XBOX_PTR(rows), (const void *)XBOX_PTR(orig_rows), orig_count * FE_ROW_SIZE);
    mods = rows + orig_count * FE_ROW_SIZE;
    memcpy((void *)XBOX_PTR(mods), (const void *)XBOX_PTR(mods - FE_ROW_SIZE), FE_ROW_SIZE);
    /* A screen that places its rows (Pause / Options) gives each its own top
     * and bottom at +0x08 and +0x10: the Mods row keeps the spacing of the
     * last two. Options leaves them 0 for the game to lay out, and so does
     * this. */
    if (orig_count >= 2) {
        static const uint32_t k_y[2] = { 0x08, 0x10 };
        int k;
        for (k = 0; k < 2; k++) {
            float last, prev, next;
            uint32_t w = MEM32(mods - FE_ROW_SIZE + k_y[k]), v = MEM32(mods - 2 * FE_ROW_SIZE + k_y[k]);
            memcpy(&last, &w, 4);
            memcpy(&prev, &v, 4);
            next = last + (last - prev);
            memcpy(&w, &next, 4);
            MEM32(mods + k_y[k]) = w;
        }
    }
    MEM32(mods + 0x48) = 1;                /* can take the cursor, not focused */
    MEM32(mods + 0x4C) = FE_MODS_LABEL;
    MEM32(mods + 0x58) = 0;                /* opens no screen of the game's */
    MEM32(mods + 0x5C) = FE_VA_MODS_ROW;
    MEM32(desc + 4) = rows;
    MEM32(desc + 8) = orig_count + 1;
    MEM32(desc + 0x38) = tick;
    fprintf(stderr, "[MODS] Mods row added to screen %08X (rows %08X -> %08X, %u -> %u)\n",
            desc, orig_rows, rows, orig_count, orig_count + 1);
    return 1;
}

static int g_installed;              /* 1 done, -1 off */
static int g_wide_applied = -1;      /* the camera rows as last applied */
static int g_fov_applied, g_boost_applied = 100;

static void fe_install(void)
{
    static volatile LONG busy;
    if (!g_mods_text || InterlockedCompareExchange(&busy, 1, 0))
        return;                        /* burnout_frontend_init has not run, or another thread is here */
    /* The rows' constructors have run once Controls and Load / Save (Options),
     * Audio and Controls (Pause / Options) carry their labels. */
    if (MEM32(FE_OPTIONS_ROWS + 0x4C) == 0x40u && MEM32(FE_OPTIONS_ROWS + 3 * FE_ROW_SIZE + 0x4C) == 0x12u &&
        MEM32(FE_PAUSE_ROWS + FE_ROW_SIZE + 0x4C) == 0x1B2u && MEM32(FE_PAUSE_ROWS + 2 * FE_ROW_SIZE + 0x4C) == 0x1B3u &&
        fe_install_labels()) {
        int title = fe_install_row(FE_OPTIONS, FE_OPTIONS_ROWS, 4, g_options_rows, FE_VA_OPTIONS_TICK);
        int pause = fe_install_row(FE_PAUSE_OPTIONS, FE_PAUSE_ROWS, 3, g_pause_rows, FE_VA_OPTIONS_TICK);
        g_installed = title || pause ? 1 : -1;
        if (!title || !pause)
            fprintf(stderr, "[MODS] %s is not as expected: no Mods row there\n",
                    !title ? "the title screen's Options" : "the pause menu's Options");
    }
    busy = 0;
}

/* Burnout's pages: what does something here. Its races draw with the GPU's
 * fog on (916 of 1,056 sampled draws, linear: debug-instruments/menu-research/
 * fog-check.sh), so the fog rows work. Bloom and Shadow quality are written
 * for Breakdown's passes and do nothing here; Frame rate never (Burnout
 * counts its time in frames). Widescreen, Field of view and Boost view reshape
 * the cameras (src/camera.c) and HUD keeps the flat 2D at 4:3 in a wide frame
 * (the engine's d3d8_mods_squeeze_2d), all as the rows change: fe_view_poll. */
extern void burnout_widescreen_changed(int wide);   /* main.c: the window */
extern void burnout_camera_refresh(void);           /* src/camera.c */
extern void burnout_camera_trace(void);
extern void burnout_keys_init(void);                /* src/keyboard.c */
extern void burnout_keys_apply(XBOX_INPUT_STATE *state);

static const D3D8ModId k_burnout_display[] = {
    D3D8_MOD_RESOLUTION, D3D8_MOD_WIDESCREEN, D3D8_MOD_HUD, D3D8_MOD_BRIGHTNESS, D3D8_MOD_MIPMAPS, D3D8_MOD_ANISO,
};
static const D3D8ModId k_burnout_camera[] = {
    D3D8_MOD_FOV_OFFSET, D3D8_MOD_FOV_BOOST,
};
static const D3D8ModId k_burnout_effects[] = {
    D3D8_MOD_FOG_INTENSITY, D3D8_MOD_FOG_DISTANCE, D3D8_MOD_FOG_BRIGHTNESS,
};
/* The keyboard's driving keys (src/keyboard.c names the rows). */
static const D3D8ModId k_burnout_keys[] = {
    D3D8_MOD_KEY_1, D3D8_MOD_KEY_2, D3D8_MOD_KEY_3, D3D8_MOD_KEY_4, D3D8_MOD_KEY_5, D3D8_MOD_KEY_6,
    D3D8_MOD_KEY_7,
};
static const D3D8ModId k_burnout_more_controls[] = {
    D3D8_MOD_KEY_8, D3D8_MOD_KEY_9, D3D8_MOD_KEY_10, D3D8_MOD_MOUSE_STEERING, D3D8_MOD_MOUSE_SENSITIVITY,
};
#define FE_ROWS(a) a, (int)(sizeof(a) / sizeof((a)[0]))
static const D3D8ModsCategory k_burnout_categories[] = {
    { "DISPLAY", "MODS - DISPLAY", "PICTURE SIZE, SHAPE, BRIGHTNESS AND TEXTURES.", FE_ROWS(k_burnout_display) },
    { "CAMERA", "MODS - CAMERA", "HOW WIDE THE VIEW IS, AND HOW FAR BOOST WIDENS IT.", FE_ROWS(k_burnout_camera) },
    { "EFFECTS", "MODS - EFFECTS", "THE HAZE OVER THE ROAD AHEAD: HOW THICK, HOW FAR, HOW LIGHT.",
      FE_ROWS(k_burnout_effects) },
    { "KEYS", "MODS - KEYS", "KEYS OR MOUSE BUTTONS FOR DRIVING. MENUS: ARROWS, ENTER, ESC.",
      FE_ROWS(k_burnout_keys) },
    { "MORE CONTROLS", "MODS - MORE CONTROLS", "THE HORN, THE GEARS (MANUAL GEARBOX), STEERING WITH THE MOUSE.",
      FE_ROWS(k_burnout_more_controls) },
};

/* Before the title starts: the page's rows, and the guest memory the Mods
 * row needs. */
void burnout_frontend_init(void)
{
    uint32_t mem, size = 8 + FE_LANG_SLOTS * (FE_TABLE_ENTRIES + 1) * 4 + (5 + 4) * FE_ROW_SIZE;
    int i;
    d3d8_mods_set_categories(k_burnout_categories,
                             (int)(sizeof(k_burnout_categories) / sizeof(k_burnout_categories[0])));
    burnout_keys_init();
    d3d8_mods_set_about(D3D8_MOD_RESOLUTION, "HOW SHARP THE PICTURE IS. THE ORIGINAL IS 1X.");
    d3d8_mods_set_about(D3D8_MOD_BRIGHTNESS, "BRIGHTENS OR DARKENS THE PICTURE. THE ORIGINAL IS 0.");
    d3d8_mods_set_about(D3D8_MOD_WIDESCREEN, "MORE OF THE ROAD AT THE SIDES, FOR A 16 BY 9 SCREEN.");
    d3d8_mods_set_about(D3D8_MOD_FOV_OFFSET, "WIDER OR NARROWER THAN BURNOUT'S OWN VIEW, IN DEGREES.");
    d3d8_mods_set_about(D3D8_MOD_FOV_BOOST, "HOW FAR BOOSTING WIDENS THE VIEW. THE ORIGINAL IS 100%.");
    d3d8_mods_set_about(D3D8_MOD_MOUSE_STEERING, "MOVE THE MOUSE TO TURN THE WHEEL. IT STAYS TURNED UNTIL MOVED BACK.");
    d3d8_mods_set_about(D3D8_MOD_MOUSE_SENSITIVITY, "HOW FAR THE WHEEL TURNS FOR A MOUSE MOVE. 10 IS THE MIDDLE.");
    g_wide_applied = d3d8_mods_widescreen() != 0;
    g_fov_applied = d3d8_mods_get(D3D8_MOD_FOV_OFFSET);
    g_boost_applied = d3d8_mods_get(D3D8_MOD_FOV_BOOST);
    mem = xbox_HeapAlloc(size, 16);
    if (!mem) {
        fprintf(stderr, "[MODS] no guest memory for the Mods row\n");
        g_installed = -1;
        return;
    }
    memset((void *)XBOX_PTR(mem), 0, size);
    g_mods_text = mem;
    memcpy((void *)XBOX_PTR(g_mods_text), "Mods", 5);
    mem += 8;
    for (i = 0; i < FE_LANG_SLOTS; i++, mem += (FE_TABLE_ENTRIES + 1) * 4)
        g_table_copy[i] = mem;
    g_options_rows = mem;
    g_pause_rows = mem + 5 * FE_ROW_SIZE;
}

/* ── The camera rows, applied while the game runs ──
 *
 * Widescreen, Field of view and Boost view reshape every camera's frustum as
 * it is stored (src/camera.c). A paused race stores none, so on a change every
 * view takes the new shape at once (burnout_camera_refresh), and the window
 * its new shape with Widescreen (burnout_widescreen_changed, main.c). Watched on
 * every tick of Options and Pause / Options, the page open or not. */
static void fe_view_poll(void)
{
    int wide = d3d8_mods_widescreen() != 0;
    int fov = d3d8_mods_get(D3D8_MOD_FOV_OFFSET), boost = d3d8_mods_get(D3D8_MOD_FOV_BOOST);
    if (wide == g_wide_applied && fov == g_fov_applied && boost == g_boost_applied)
        return;
    if (wide != g_wide_applied)
        burnout_widescreen_changed(wide);
    g_wide_applied = wide;
    g_fov_applied = fov;
    g_boost_applied = boost;
    burnout_camera_refresh();
}

/* ── The page, driven from the pad ── */

#define FE_STICK 16000
static int g_page_was_open;
static unsigned g_held;            /* last tick's buttons, for edges */
static DWORD g_repeat_at;          /* when a held direction repeats */

static unsigned fe_pad_buttons(void)
{
    unsigned b = 0;
    DWORD port;
    for (port = 0; port < XBOX_MAX_CONTROLLERS; port++) {
        XBOX_INPUT_STATE st;
        const XBOX_GAMEPAD *g = &st.Gamepad;
        if (!xbox_InputIsConnected(port) || xbox_InputGetState(port, &st) != 0)
            continue;
        if (port == 0)
            burnout_keys_apply(&st);        /* the keyboard, as the game gets it */
        if ((g->wButtons & XBOX_GAMEPAD_DPAD_UP) || g->sThumbLY > FE_STICK) b |= D3D8_MODS_UP;
        if ((g->wButtons & XBOX_GAMEPAD_DPAD_DOWN) || g->sThumbLY < -FE_STICK) b |= D3D8_MODS_DOWN;
        if ((g->wButtons & XBOX_GAMEPAD_DPAD_LEFT) || g->sThumbLX < -FE_STICK) b |= D3D8_MODS_LEFT;
        if ((g->wButtons & XBOX_GAMEPAD_DPAD_RIGHT) || g->sThumbLX > FE_STICK) b |= D3D8_MODS_RIGHT;
        if ((g->wButtons & XBOX_GAMEPAD_START) || g->bAnalogButtons[XBOX_BUTTON_A] > XBOX_ANALOG_BUTTON_THRESHOLD)
            b |= D3D8_MODS_ACCEPT;
        if ((g->wButtons & XBOX_GAMEPAD_BACK) || g->bAnalogButtons[XBOX_BUTTON_B] > XBOX_ANALOG_BUTTON_THRESHOLD)
            b |= D3D8_MODS_BACK;
    }
    return b;
}

/* New presses, and a held direction again after 400 ms, then every 110 ms. */
static unsigned fe_pad_edges(void)
{
    const unsigned dirs = D3D8_MODS_UP | D3D8_MODS_DOWN | D3D8_MODS_LEFT | D3D8_MODS_RIGHT;
    unsigned now = fe_pad_buttons(), edges = now & ~g_held;
    DWORD t = GetTickCount();
    if (edges & dirs)
        g_repeat_at = t + 400;
    else if ((now & dirs) && (LONG)(t - g_repeat_at) >= 0) {
        edges |= now & dirs;
        g_repeat_at = t + 110;
    }
    g_held = now;
    return edges;
}

/* Burnout's look; the game draws the row. Over the paused race, a dark panel. */
static const D3D8ModsRowPlace k_burnout_place = { 0, 0, 0, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, 2 };
static const D3D8ModsRowPlace k_burnout_pause_place = { 0, 0, 0, 0, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, 3 };

/* The screen's tick: 1 lets the game run its input this frame, 0 skips it. */
static int fe_screen_tick(uint32_t desc)
{
    fe_view_poll();
    d3d8_mods_set_row_place(desc == FE_PAUSE_OPTIONS ? &k_burnout_pause_place : &k_burnout_place);
    d3d8_mods_list_seen();
    if (d3d8_mods_page_open()) {
        D3D8ModsSound sound = d3d8_mods_input(fe_pad_edges());
        if (sound == D3D8_MODS_SOUND_MOVE) fe_sound(k_sound_move);
        else if (sound == D3D8_MODS_SOUND_ACCEPT) fe_sound(k_sound_accept);
        else if (sound == D3D8_MODS_SOUND_BACK) fe_sound(k_sound_back);
        g_page_was_open = 1;
        return 0;
    }
    if (g_page_was_open) {
        /* The button that closed the page is still down: the game would take
         * it as a new press, and Back would leave Options. */
        if (fe_pad_buttons())
            return 0;
        g_page_was_open = 0;
    }
    return 1;
}

/* (desc, 0) */
static void fe_options_tick(void)
{
    eax = (uint32_t)fe_screen_tick(MEM32(esp + 4));
    esp += 4;
}

/* (row, event): 3 asks whether the cursor may land on it, 4 is accept. */
static void fe_mods_row(void)
{
    uint32_t event = MEM32(esp + 8);
    eax = 1;
    if (event == 4) {
        d3d8_mods_open_page();
        g_held = fe_pad_buttons();      /* the A that opened it is not a press on the page */
        eax = 0;                        /* the game plays its accept sound */
    }
    esp += 4;
}

/* Called first on every indirect call (recomp_lookup_manual). Returns a host
 * function for the front end's own VAs, else NULL. */
recomp_func_t burnout_frontend_lookup(uint32_t va)
{
    if (!g_installed)
        fe_install();
    else if (g_installed > 0) {
        /* Should the game put its own tables back (sub_0007C883 again), the
         * Mods label would read past the end of one: put the copies back. Seven
         * loads a call; the slots are written only at boot. */
        int i;
        for (i = 0; i < FE_LANG_SLOTS; i++)
            if (MEM32(FE_TABLES + 4u * (uint32_t)i) != g_table_copy[i]) {
                fprintf(stderr, "[MODS] the game reset its language tables; copies put back\n");
                fe_install_labels();
                break;
            }
    }
    fe_trace_poll();
    burnout_camera_trace();
    if (va == FE_VA_MODS_ROW) return fe_mods_row;
    if (va == FE_VA_OPTIONS_TICK) return fe_options_tick;
    return (recomp_func_t)0;
}
