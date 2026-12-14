/*
 * Burnout on the keyboard and mouse: driving keys and mouse buttons the
 * player chooses on the Mods page (Keys and More controls), steering with
 * the mouse, and the menus on fixed keys.
 *
 * Burnout reads the pad as 20 inputs (sub_00073FBC, by number) and drives
 * from them in sub_000BF7F5: the right trigger accelerates, the left brakes
 * and reverses, the left stick steers (its x cubed, plus the D-pad's right
 * minus left, so the D-pad is full lock), A boosts, Y and X change gear (with
 * the manual gearbox), a stick click sounds the horn. The race (sub_000ED72C)
 * looks back while B is held and changes camera on White. Menus move on the
 * D-pad, choose with A and go back with B; one screen at the start wants
 * START, and A with START is one press on every screen (tested). The game
 * has no button layouts of its own: Options / Controls / Player One holds
 * only Vibration. Findings: HeroLab Burnout 73d6e011.
 *
 * So keys become pad inputs, merged into port 0 where the game reads it (the
 * XInputGetState override in recomp_manual.c) and where the Mods page does
 * (frontend.c). A controller works alongside; the engine's own keyboard
 * stand-in is off.
 *
 * DRIVING (no menu up: no screen on top of the menu stack, the game's own
 * test in sub_000BF7F5; the depth stays 1 through a race), the player's keys:
 *   Accelerate RT, Brake / reverse LT, Steer left and right the left stick,
 *   Boost A, Look back B, Change camera White, Horn the left stick click,
 *   Gear up Y, Gear down X; Esc or Enter is START (pause).
 * Steering ramps: a key turns the wheel to full lock in STEER_ON seconds and
 * lets it back in STEER_OFF, so a tap is a small correction. The stick gets
 * the cube root of the steering, as the game cubes it. With both held, the
 * one pressed last steers.
 * MENUS (a menu up), fixed: the arrows or W A S D move (the D-pad), Enter
 * chooses (A with START: the menus take START as A, sub_000E663D), Space
 * chooses (A), Esc or Backspace goes back (B). Game Paused has no Back, so
 * there Esc is START while Continue has the focus, as it has when the pause
 * menu opens: it resumes the race, and never chooses Restart or Quit.
 * A menu key (those above) held across a change between menus and driving
 * does nothing until it is let go: the Esc that pauses a race is not also
 * Back on the pause menu, nor the Enter on Continue a pause again. A driving
 * key held through the pause still drives after it, and one with no menu
 * meaning drives whenever a race is on, wherever it went down.
 *
 * Letters are placed by where they sit on the keyboard (scan codes): W A S D
 * on a QWERTY keyboard is Z Q S D on an AZERTY one.
 *
 * THE MOUSE. Its five buttons are keys like any other (a row takes one as it
 * takes a key), and so is each way of the wheel: a notch is a short press,
 * for Change camera, the gears or the horn. Mouse steering (More controls,
 * off at first): in a race the cursor is hidden and kept in the window, and
 * moving the mouse sideways turns the wheel, which stays turned until the
 * mouse moves back, like a wheel held in place; at sensitivity 10 full lock
 * is 600 counts (about 2 cm at 800 dots an inch). A steering key steers
 * while held and puts the wheel back in the middle. Menus, the pause and
 * another window in front give the cursor back. Raw input (WM_INPUT) brings
 * the counts and the wheel; main.c's window procedure hands messages to
 * burnout_mouse_message first.
 *
 * TESTS. XBOXRECOMP_KEY_SCRIPT="SECONDS=KEYS;..." stands in for the keyboard
 * as XBOXRECOMP_PAD_SCRIPT does for the pad: KEYS are '+'-joined names held
 * until the next event (a letter or digit, SPACE ENTER ESC BACKSPACE DELETE
 * TAB UP DOWN LEFT RIGHT LSHIFT RSHIFT LCTRL RCTRL LALT RALT F1-F12, the
 * mouse's LMB RMB MMB MOUSE4 MOUSE5; WHEELUP and WHEELDOWN one notch as the
 * event starts; MX<n> mouse counts across at every pad read while the event
 * lasts, the mouse counting as taken), an empty list lets go of everything,
 * and seconds count from the game's start (burnout_keys_init). The Mods page
 * reads the same keys (d3d8_mods_set_key_reader). XBOXRECOMP_KEY_TRACE=1
 * logs what the keys send whenever it changes.
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "xinput_xbox.h"            /* windows.h, before the register aliases */
#include "d3d8_mods.h"
#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_funcs.h"

#define FE_STACK_DEPTH  0x0079D570u  /* the menu stack's depth (frontend.c) */
#define FE_STACK        0x0079D54Cu  /* and the stack: entry [depth] is the screen on top */
#define FE_GAME_PAUSED  0x001B0338u  /* the pause menu's screen */
#define FE_CURSOR       0x30u        /* a screen's focused row */
#define PAUSE_CONTINUE  3            /* Game Paused's Continue row */

#define STEER_ON   0.20f             /* seconds from the middle to full lock */
#define STEER_OFF  0.10f             /* and back */

enum { ACT_ACCEL, ACT_BRAKE, ACT_LEFT, ACT_RIGHT, ACT_BOOST, ACT_LOOK_BACK, ACT_CAMERA,
       ACT_HORN, ACT_GEAR_UP, ACT_GEAR_DOWN, ACT_COUNT };

/* Each action's row and its default keys: the first by its place on the
 * keyboard (a scan code) when scan is set, else vk1; the second vk2. */
static const struct {
    D3D8ModId row;
    const char *ini, *label;
    int scan, vk1, vk2;
} k_actions[ACT_COUNT] = {
    { D3D8_MOD_KEY_1, "KEY_ACCELERATE", "ACCELERATE", 0x11, 'W', VK_UP },
    { D3D8_MOD_KEY_2, "KEY_BRAKE", "BRAKE / REVERSE", 0x1F, 'S', VK_DOWN },
    { D3D8_MOD_KEY_3, "KEY_STEER_LEFT", "STEER LEFT", 0x1E, 'A', VK_LEFT },
    { D3D8_MOD_KEY_4, "KEY_STEER_RIGHT", "STEER RIGHT", 0x20, 'D', VK_RIGHT },
    { D3D8_MOD_KEY_5, "KEY_BOOST", "BOOST", 0, VK_SPACE, VK_LSHIFT },
    { D3D8_MOD_KEY_6, "KEY_LOOK_BACK", "LOOK BACK", 0x13, 'R', 0 },
    { D3D8_MOD_KEY_7, "KEY_CAMERA", "CHANGE CAMERA", 0x2E, 'C', 0 },
    { D3D8_MOD_KEY_8, "KEY_HORN", "HORN", 0x23, 'H', 0 },
    { D3D8_MOD_KEY_9, "KEY_GEAR_UP", "GEAR UP", 0x12, 'E', 0 },
    { D3D8_MOD_KEY_10, "KEY_GEAR_DOWN", "GEAR DOWN", 0x10, 'Q', 0 },
};

/* The fixed menu keys W A S D, by place too (scan codes 0x11 0x1E 0x1F 0x20). */
static int g_menu_w = 'W', g_menu_a = 'A', g_menu_s = 'S', g_menu_d = 'D';

static int vk_at(int scan, int fallback)
{
    UINT vk = MapVirtualKeyW((UINT)scan, MAPVK_VSC_TO_VK);
    return vk > 0 && vk < 0x100 ? (int)vk : fallback;
}

/* ── Scripted keys ───────────────────────────────────────────────── */

#define SCRIPT_MAX 256
typedef struct { double at; unsigned char keys[8]; int n; int mx, wheel; } KeyEvent;
static KeyEvent g_script[SCRIPT_MAX];
static int g_script_count;
static LARGE_INTEGER g_t0, g_freq;

static int script_vk(const char *p, size_t n)
{
    static const struct { const char *name; int vk; } k_names[] = {
        { "SPACE", VK_SPACE }, { "ENTER", VK_RETURN }, { "ESC", VK_ESCAPE }, { "BACKSPACE", VK_BACK },
        { "DELETE", VK_DELETE }, { "TAB", VK_TAB }, { "UP", VK_UP }, { "DOWN", VK_DOWN },
        { "LEFT", VK_LEFT }, { "RIGHT", VK_RIGHT }, { "LSHIFT", VK_LSHIFT }, { "RSHIFT", VK_RSHIFT },
        { "LCTRL", VK_LCONTROL }, { "RCTRL", VK_RCONTROL }, { "LALT", VK_LMENU }, { "RALT", VK_RMENU },
        { "LMB", VK_LBUTTON }, { "RMB", VK_RBUTTON }, { "MMB", VK_MBUTTON }, { "MOUSE4", VK_XBUTTON1 },
        { "MOUSE5", VK_XBUTTON2 },
    };
    char tok[16];
    size_t i;
    if (n == 0 || n >= sizeof(tok))
        return 0;
    for (i = 0; i < n; i++)
        tok[i] = (char)toupper((unsigned char)p[i]);
    tok[n] = 0;
    if (n == 1 && isalnum((unsigned char)tok[0]))
        return tok[0];
    if (tok[0] == 'F' && atoi(tok + 1) >= 1 && atoi(tok + 1) <= 12)
        return VK_F1 + atoi(tok + 1) - 1;
    for (i = 0; i < sizeof(k_names) / sizeof(k_names[0]); i++)
        if (!strcmp(tok, k_names[i].name))
            return k_names[i].vk;
    return 0;
}

static void script_setup(void)
{
    const char *s = getenv("XBOXRECOMP_KEY_SCRIPT"), *p;
    if (!s || !*s)
        return;
    for (p = s; *p && g_script_count < SCRIPT_MAX; ) {
        const char *end = p, *eq, *q;
        KeyEvent *k = &g_script[g_script_count];
        while (*end && *end != ';' && *end != ',')
            end++;
        eq = memchr(p, '=', (size_t)(end - p));
        if (!eq) {
            fprintf(stderr, "[KEYS] XBOXRECOMP_KEY_SCRIPT does not parse; ignoring it\n");
            g_script_count = 0;
            return;
        }
        k->at = atof(p);
        k->n = 0;
        k->mx = 0;
        k->wheel = 0;
        for (q = eq + 1; q < end; ) {
            const char *plus = q;
            int vk;
            while (plus < end && *plus != '+')
                plus++;
            if (plus - q == 7 && !_strnicmp(q, "WHEELUP", 7)) {
                k->wheel++;
                q = plus + 1;
                continue;
            }
            if (plus - q == 9 && !_strnicmp(q, "WHEELDOWN", 9)) {
                k->wheel--;
                q = plus + 1;
                continue;
            }
            if (plus - q > 2 && (q[0] == 'M' || q[0] == 'm') && (q[1] == 'X' || q[1] == 'x')) {
                k->mx = atoi(q + 2);
                q = plus + 1;
                continue;
            }
            vk = script_vk(q, (size_t)(plus - q));
            if (!vk) {
                fprintf(stderr, "[KEYS] XBOXRECOMP_KEY_SCRIPT: unknown key near '%.*s'; ignoring it\n",
                        (int)(plus - q), q);
                g_script_count = 0;
                return;
            }
            if (k->n < (int)sizeof(k->keys))
                k->keys[k->n++] = (unsigned char)vk;
            q = plus + 1;
        }
        g_script_count++;
        p = *end ? end + 1 : end;
    }
    fprintf(stderr, "[KEYS] key script: %d event(s)\n", g_script_count);
}

static double seconds_now(void)
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (double)(now.QuadPart - g_t0.QuadPart) / (double)g_freq.QuadPart;
}

/* The script's keys held now: the last event at or before now. */
static const KeyEvent *script_now(void)
{
    double t = seconds_now();
    const KeyEvent *held = NULL;
    int i;
    for (i = 0; i < g_script_count && g_script[i].at <= t; i++)
        held = &g_script[i];
    return held;
}

/* ── The wheel ──────────────────────────────────────────────────────
 * A notch has no "held": each one is a short press of its pseudo key
 * (D3D8_MODS_VK_WHEEL_UP / _DOWN), down WHEEL_PRESS seconds and then up as
 * long before the next, so the game sees every notch as a press of its own. */
#define WHEEL_PRESS 0.06
typedef struct { int pending; double down_until, up_until; } WheelTaps;
static WheelTaps g_wheel_up, g_wheel_down;

static void wheel_feed(WheelTaps *w, int notches, double now)
{
    w->pending += notches;
    if (w->pending > 8)
        w->pending = 8;
    if (w->pending > 0 && now >= w->up_until) {
        w->pending--;
        w->down_until = now + WHEEL_PRESS;
        w->up_until = now + 2 * WHEEL_PRESS;
    }
}

/* Whether a key is down: the script's, or the keyboard's while a window of
 * this process has the focus (typing elsewhere drives nothing). */
static int key_down(int vk)
{
    if (vk == D3D8_MODS_VK_WHEEL_UP || vk == D3D8_MODS_VK_WHEEL_DOWN)
        return seconds_now() < (vk == D3D8_MODS_VK_WHEEL_UP ? g_wheel_up : g_wheel_down).down_until;
    if (g_script_count > 0) {
        const KeyEvent *ev = script_now();
        int i;
        for (i = 0; ev && i < ev->n; i++)
            if (ev->keys[i] == vk)
                return 1;
        return 0;
    } else {
        HWND fg = GetForegroundWindow();
        DWORD pid = 0;
        if (!fg)
            return 0;
        GetWindowThreadProcessId(fg, &pid);
        return pid == GetCurrentProcessId() && (GetAsyncKeyState(vk) & 0x8000) != 0;
    }
}

/* ── The mouse, on the window's thread ─────────────────────────────────
 * Raw input brings the mouse's own counts (no pointer speed, no screen
 * edge) and the wheel to the game's window; main.c's window procedure hands
 * every message here first. While Mouse steering is on and a race is on,
 * the pad read asks for the mouse (WM_BURNOUT_MOUSE): the cursor is hidden
 * and kept inside the window. Menus, the pause and another window in front
 * give it back. */
#define WM_BURNOUT_MOUSE (WM_APP + 0x52)   /* wParam 1 takes the mouse, 0 gives it back */
static volatile LONG g_mouse_dx;           /* counts across since the last pad read */
static volatile LONG g_wheel_units;        /* wheel since then, 120 a notch, + away from you */
static volatile HWND g_mouse_hwnd;
static volatile LONG g_mouse_taken;        /* as the window thread last set it */
static int g_cursor_hidden;                /* window thread only */

static void mouse_take(HWND h, int take)
{
    if (take) {
        RECT r;
        GetClientRect(h, &r);
        MapWindowPoints(h, NULL, (POINT *)&r, 2);
        ClipCursor(&r);
        if (!g_mouse_taken)
            SetCursorPos((r.left + r.right) / 2, (r.top + r.bottom) / 2);
        if (!g_cursor_hidden) {
            ShowCursor(FALSE);
            g_cursor_hidden = 1;
        }
        SetCursor(NULL);
    } else {
        ClipCursor(NULL);
        if (g_cursor_hidden) {
            ShowCursor(TRUE);
            g_cursor_hidden = 0;
        }
    }
    InterlockedExchange(&g_mouse_taken, take);
}

int burnout_mouse_message(HWND h, UINT msg, WPARAM wp, LPARAM lp, LRESULT *result)
{
    if (!g_mouse_hwnd && msg != WM_NCCREATE && msg != WM_CREATE && msg != WM_NCCALCSIZE &&
            msg != WM_GETMINMAXINFO) {
        RAWINPUTDEVICE rid;
        rid.usUsagePage = 0x01;    /* generic desktop */
        rid.usUsage = 0x02;        /* mouse */
        rid.dwFlags = 0;           /* while a window of ours is in front */
        rid.hwndTarget = h;
        g_mouse_hwnd = h;
        if (RegisterRawInputDevices(&rid, 1, sizeof(rid)))
            fprintf(stderr, "[KEYS] raw mouse input on window %p\n", (void *)h);
        else
            fprintf(stderr, "[KEYS] raw mouse input failed (%lu): no mouse steering or wheel\n", GetLastError());
    }
    switch (msg) {
    case WM_INPUT: {
        RAWINPUT ri;
        UINT size = sizeof(ri);
        if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
                ri.header.dwType == RIM_TYPEMOUSE) {
            if (!(ri.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE))
                InterlockedExchangeAdd(&g_mouse_dx, ri.data.mouse.lLastX);
            if (ri.data.mouse.usButtonFlags & RI_MOUSE_WHEEL)
                InterlockedExchangeAdd(&g_wheel_units, (SHORT)ri.data.mouse.usButtonData);
        }
        return 0;                  /* DefWindowProc still has to see it */
    }
    case WM_SETCURSOR:
        if (g_mouse_taken && LOWORD(lp) == HTCLIENT) {
            SetCursor(NULL);
            *result = TRUE;
            return 1;
        }
        return 0;
    case WM_BURNOUT_MOUSE:
        mouse_take(h, (int)wp);
        *result = 0;
        return 1;
    }
    (void)wp;
    return 0;
}

static int window_focused(void)
{
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (!fg)
        return 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

/* ── Setup ────────────────────────────────────────────────────────── */

static int g_ready, g_trace;

void burnout_keys_init(void)
{
    char line[512], a[24], b[24];
    size_t used = 0;
    int i;

    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_t0);
    g_menu_w = vk_at(0x11, 'W');
    g_menu_a = vk_at(0x1E, 'A');
    g_menu_s = vk_at(0x1F, 'S');
    g_menu_d = vk_at(0x20, 'D');
    for (i = 0; i < ACT_COUNT; i++) {
        int first = k_actions[i].scan ? vk_at(k_actions[i].scan, k_actions[i].vk1) : k_actions[i].vk1;
        d3d8_mods_set_key_row(k_actions[i].row, k_actions[i].ini, k_actions[i].label,
                              D3D8_MODS_KEYS(first, k_actions[i].vk2));
    }
    d3d8_mods_set_key_reader(key_down);
    xbox_InputSetKeyboardKeys(0);
    script_setup();
    g_trace = getenv("XBOXRECOMP_KEY_TRACE") && getenv("XBOXRECOMP_KEY_TRACE")[0] == '1';

    line[0] = 0;
    for (i = 0; i < ACT_COUNT && used < sizeof(line); i++) {
        int v = d3d8_mods_get(k_actions[i].row);
        d3d8_mods_key_name(D3D8_MODS_KEY_FIRST(v), a, sizeof(a));
        d3d8_mods_key_name(D3D8_MODS_KEY_SECOND(v), b, sizeof(b));
        used += (size_t)snprintf(line + used, sizeof(line) - used, "%s%s %s%s%s", i ? "; " : "",
                                 k_actions[i].ini + 4, a[0] ? a : "-", b[0] ? ", " : "", b);
    }
    fprintf(stderr, "[KEYS] %s\n", line);
    g_ready = 1;
}

/* ── The keys, each pad read ──────────────────────────────────────── */

enum { MODE_UP, MODE_DRIVE, MODE_MENU };
static unsigned char g_mode[256];   /* what each key meant when it went down */
static unsigned g_order[256];       /* and when, for "the one pressed last" */
static unsigned g_presses;
static float g_steer;               /* -1 full left .. 1 full right */
static double g_steer_at;
static XBOX_GAMEPAD g_last_sent;
static DWORD g_packets;
static float g_mouse_turn;          /* -1 .. 1: where the mouse has turned the wheel */
static int g_mouse_asked = -1, g_mouse_reads, g_script_applied = -1;
static unsigned g_steer_key_seen;   /* the latest steering key press already seen */

#define MOUSE_FULL_LOCK 6000.0f     /* counts to full lock at sensitivity 1; 600 at 10 */
#define MOUSE_MIDDLE    0.03f       /* this near the middle is straight ahead */

/* The wheel's notches since the last read become taps; the script's come
 * once, as its event starts. */
static void wheel_read(const KeyEvent *ev)
{
    double now = seconds_now();
    int up = 0, down = 0;
    if (g_script_count > 0) {
        int index = ev ? (int)(ev - g_script) : -1;
        if (index != g_script_applied) {
            g_script_applied = index;
            if (ev && ev->wheel > 0) up = ev->wheel;
            if (ev && ev->wheel < 0) down = -ev->wheel;
        }
    } else {
        LONG units = g_wheel_units, notches = units / 120;
        if (notches) {
            InterlockedExchangeAdd(&g_wheel_units, -notches * 120);
            if (notches > 0) up = (int)notches; else down = (int)-notches;
        }
    }
    wheel_feed(&g_wheel_up, up, now);
    wheel_feed(&g_wheel_down, down, now);
}

/* Mouse steering: taken in a race with the row on and our window in front;
 * the counts move the wheel, which stays where they leave it. */
static int mouse_steering(int menu, const KeyEvent *ev)
{
    int on = d3d8_mods_get(D3D8_MOD_MOUSE_STEERING) != 0;
    int take = !menu && on && (g_script_count > 0 || window_focused());
    LONG dx = InterlockedExchange(&g_mouse_dx, 0);
    if (g_script_count > 0)
        dx = ev ? ev->mx : 0;
    if (g_mouse_hwnd && g_script_count == 0 && (take != g_mouse_asked || (take && ++g_mouse_reads % 30 == 0)))
        PostMessageW(g_mouse_hwnd, WM_BURNOUT_MOUSE, (WPARAM)take, 0);
    if (take != g_mouse_asked && (g_mouse_asked >= 0 || take))
        fprintf(stderr, "[KEYS] %.3f mouse %s\n", seconds_now(), take ? "taken for steering" : "given back");
    g_mouse_asked = take;
    if (!take) {
        g_mouse_turn = 0.0f;
        return 0;
    }
    g_mouse_turn += (float)dx * (float)d3d8_mods_get(D3D8_MOD_MOUSE_SENSITIVITY) / MOUSE_FULL_LOCK;
    if (g_mouse_turn > 1.0f) g_mouse_turn = 1.0f;
    if (g_mouse_turn < -1.0f) g_mouse_turn = -1.0f;
    return 1;
}

/* The screen on top of the menu stack: none (0) while driving, as
 * sub_000BF7F5 asks it. */
static uint32_t top_screen(void)
{
    int32_t depth = (int32_t)MEM32(FE_STACK_DEPTH);
    return depth >= 1 && depth < 16 ? MEM32(FE_STACK + 4u * (uint32_t)depth) : 0;
}

/* A key's state this read: down in the given mode (it went down in it). */
static int held_as(int vk, int mode)
{
    return vk > 0 && vk < 256 && g_mode[vk] == mode;
}

static void note_key(int vk, int menu)
{
    if (vk <= 0 || vk >= 256)
        return;
    if (!key_down(vk))
        g_mode[vk] = MODE_UP;
    else if (g_mode[vk] == MODE_UP) {
        g_mode[vk] = (unsigned char)(menu ? MODE_MENU : MODE_DRIVE);
        g_order[vk] = ++g_presses;
    }
}

/* The fixed menu keys: they move, choose and go back in menus. */
static int menu_key(int vk)
{
    return vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT || vk == g_menu_w ||
           vk == g_menu_a || vk == g_menu_s || vk == g_menu_d || vk == VK_RETURN || vk == VK_SPACE ||
           vk == VK_ESCAPE || vk == VK_BACK;
}

/* A key drives: down while driving, or down anywhere if menus give it no
 * meaning. */
static int drives(int vk)
{
    return held_as(vk, MODE_DRIVE) || (!menu_key(vk) && held_as(vk, MODE_MENU));
}

/* The latest press among an action's keys that drive now: 0 none. */
static unsigned action_held(int act)
{
    int v = d3d8_mods_get(k_actions[act].row);
    int first = D3D8_MODS_KEY_FIRST(v), second = D3D8_MODS_KEY_SECOND(v);
    unsigned at = 0;
    if (drives(first) && g_order[first] > at) at = g_order[first];
    if (drives(second) && g_order[second] > at) at = g_order[second];
    return at;
}

static void press(XBOX_GAMEPAD *g, int analog)
{
    g->bAnalogButtons[analog] = 255;
}

static void steer(XBOX_GAMEPAD *g, unsigned left, unsigned right)
{
    double now = seconds_now(), dt = now - g_steer_at;
    int target = left && right ? (left > right ? -1 : 1) : left ? -1 : right ? 1 : 0;
    g_steer_at = now;
    if (dt < 0.0) dt = 0.0;
    if (dt > 0.1) dt = 0.1;
    if (target == 0) {
        float step = (float)dt / STEER_OFF;
        g_steer = g_steer > step ? g_steer - step : g_steer < -step ? g_steer + step : 0.0f;
    } else {
        float step = (float)dt / STEER_ON;
        if (g_steer * (float)target < 0.0f)
            g_steer = 0.0f;
        g_steer += step * (float)target;
        if (g_steer > 1.0f) g_steer = 1.0f;
        if (g_steer < -1.0f) g_steer = -1.0f;
    }
    if (g_steer != 0.0f)
        g->sThumbLX = (SHORT)(cbrtf(g_steer) * 32767.0f);
}

void burnout_keys_apply(XBOX_INPUT_STATE *state)
{
    XBOX_GAMEPAD keys, *g = &state->Gamepad;
    uint32_t top;
    int menu, mouse, i;

    if (!g_ready)
        return;
    top = top_screen();
    menu = top != 0;
    if (g_trace) {
        static int was = -1;
        if (menu != was)
            fprintf(stderr, "[KEYS] %.3f %s (menu depth %d)\n", seconds_now(), menu ? "menus" : "driving",
                    (int)(int32_t)MEM32(FE_STACK_DEPTH));
        was = menu;
    }

    {
        const KeyEvent *ev = g_script_count > 0 ? script_now() : NULL;
        wheel_read(ev);
        mouse = mouse_steering(menu, ev);
    }

    /* Every key that means something, menu or driving. */
    for (i = 0; i < ACT_COUNT; i++) {
        int v = d3d8_mods_get(k_actions[i].row);
        note_key(D3D8_MODS_KEY_FIRST(v), menu);
        note_key(D3D8_MODS_KEY_SECOND(v), menu);
    }
    note_key(VK_UP, menu); note_key(VK_DOWN, menu); note_key(VK_LEFT, menu); note_key(VK_RIGHT, menu);
    note_key(g_menu_w, menu); note_key(g_menu_a, menu); note_key(g_menu_s, menu); note_key(g_menu_d, menu);
    note_key(VK_RETURN, menu); note_key(VK_SPACE, menu); note_key(VK_ESCAPE, menu); note_key(VK_BACK, menu);

    memset(&keys, 0, sizeof(keys));
    if (!menu) {
        if (action_held(ACT_ACCEL)) press(&keys, XBOX_BUTTON_RTRIGGER);
        if (action_held(ACT_BRAKE)) press(&keys, XBOX_BUTTON_LTRIGGER);
        if (action_held(ACT_BOOST)) press(&keys, XBOX_BUTTON_A);
        if (action_held(ACT_LOOK_BACK)) press(&keys, XBOX_BUTTON_B);
        if (action_held(ACT_CAMERA)) press(&keys, XBOX_BUTTON_WHITE);
        if (action_held(ACT_GEAR_UP)) press(&keys, XBOX_BUTTON_Y);
        if (action_held(ACT_GEAR_DOWN)) press(&keys, XBOX_BUTTON_X);
        if (action_held(ACT_HORN)) keys.wButtons |= XBOX_GAMEPAD_LEFT_THUMB;
        if (held_as(VK_ESCAPE, MODE_DRIVE) || (held_as(VK_RETURN, MODE_DRIVE) && (g_script_count || !key_down(VK_MENU))))
            keys.wButtons |= XBOX_GAMEPAD_START;
        {
            unsigned left = action_held(ACT_LEFT), right = action_held(ACT_RIGHT);
            unsigned latest = left > right ? left : right;
            steer(&keys, left, right);
            /* A steering key takes the wheel back to the middle; the mouse
             * steers when none is held. */
            if (latest && latest != g_steer_key_seen)
                g_mouse_turn = 0.0f;
            g_steer_key_seen = latest;
            if (mouse && !left && !right) {
                float t = g_mouse_turn, a = t < 0.0f ? -t : t;
                if (a > MOUSE_MIDDLE) {
                    a = (a - MOUSE_MIDDLE) / (1.0f - MOUSE_MIDDLE);
                    keys.sThumbLX = (SHORT)(cbrtf(t < 0.0f ? -a : a) * 32767.0f);
                }
            }
        }
    } else {
        /* Straight back to the middle: a stick left over would move a cursor. */
        g_steer = 0.0f;
        g_steer_at = seconds_now();
        if (held_as(VK_UP, MODE_MENU) || held_as(g_menu_w, MODE_MENU)) keys.wButtons |= XBOX_GAMEPAD_DPAD_UP;
        if (held_as(VK_DOWN, MODE_MENU) || held_as(g_menu_s, MODE_MENU)) keys.wButtons |= XBOX_GAMEPAD_DPAD_DOWN;
        if (held_as(VK_LEFT, MODE_MENU) || held_as(g_menu_a, MODE_MENU)) keys.wButtons |= XBOX_GAMEPAD_DPAD_LEFT;
        if (held_as(VK_RIGHT, MODE_MENU) || held_as(g_menu_d, MODE_MENU)) keys.wButtons |= XBOX_GAMEPAD_DPAD_RIGHT;
        /* Alt+Enter is full screen, not a choice. */
        if (held_as(VK_RETURN, MODE_MENU) && (g_script_count || !key_down(VK_MENU))) {
            press(&keys, XBOX_BUTTON_A);
            keys.wButtons |= XBOX_GAMEPAD_START;
        }
        if (held_as(VK_SPACE, MODE_MENU)) press(&keys, XBOX_BUTTON_A);
        if (held_as(VK_ESCAPE, MODE_MENU)) {
            if (top == FE_GAME_PAUSED && MEM32(top + FE_CURSOR) == PAUSE_CONTINUE)
                keys.wButtons |= XBOX_GAMEPAD_START;
            else
                press(&keys, XBOX_BUTTON_B);
        }
        if (held_as(VK_BACK, MODE_MENU)) press(&keys, XBOX_BUTTON_B);
    }

    /* Into the pad's state: buttons added, analog the larger, the stick the
     * keys' while they steer. The packet number moves when the keys do. */
    if (memcmp(&keys, &g_last_sent, sizeof(keys)) != 0) {
        if (g_trace) {
            static const char *const k_analog[8] = { "A", "B", "X", "Y", "BLACK", "WHITE", "LT", "RT" };
            char out[160];
            size_t n = 0;
            out[0] = 0;
            for (i = 0; i < 8; i++)
                if (keys.bAnalogButtons[i])
                    n += (size_t)snprintf(out + n, sizeof(out) - n, " %s", k_analog[i]);
            fprintf(stderr, "[KEYS] %.3f %s buttons %04X%s LX %d\n", seconds_now(), menu ? "menu" : "drive",
                    keys.wButtons, out, keys.sThumbLX);
        }
        g_last_sent = keys;
        g_packets++;
    }
    g->wButtons |= keys.wButtons;
    for (i = 0; i < 8; i++)
        if (keys.bAnalogButtons[i] > g->bAnalogButtons[i])
            g->bAnalogButtons[i] = keys.bAnalogButtons[i];
    if (keys.sThumbLX)
        g->sThumbLX = keys.sThumbLX;
    state->dwPacketNumber += g_packets;
}
