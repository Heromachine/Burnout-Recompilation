/*
 * Burnout's cameras: Widescreen, Field of view and Boost view (the Mods page)
 * on every camera, as each one stores its frustum.
 *
 * Every camera mode ends by handing its view a frustum, the tangents of the
 * half angles across and up, through sub_000197FD(view, float pair[2]) (view
 * +0x68 / +0x6C, their inverses at +0x70 / +0x74, then sub_00025FDD rebuilds
 * the projection). recomp_manual.c defines that function by hand and comes
 * here: the pair the game made is reshaped, then stored as the original does,
 * step for step. Culling uses the same view, so it follows.
 *
 * Burnout stays in its 4:3 mode (the engine answers XC_VIDEO as a 4:3 TV), so
 * every camera hands over a 4:3 frustum, whichever way it builds one: the race
 * cameras (sub_0008C148 and the other modes under sub_0008EF61, every frame)
 * as tan(fov / 2) * aspect / (4/3) across and tan(fov / 2) / (4/3) up, the
 * front end's (sub_000888FF) as tan(fov / 2) across and that / aspect up, the
 * car viewer's (sub_000DB8DB) as the first, and one fixed view (sub_000DDA72)
 * as 0.8 by 0.6. At aspect 4:3 they all agree: across = tan(fov / 2), fov the
 * view's width at 4:3. The game's own widescreen mode (the TV setting, the
 * cameras' +0x620) widened the race cameras but cut the front end's height,
 * hence not used.
 *
 *  - Field of view adds degrees to fov.
 *  - Boost view scales how far the view is past the camera's own field of
 *    view: boosting, the race camera's fov grows 20 degrees a second towards
 *    110 (sub_0008C148), and falls back to its own (the FOV table at 0x1ACF50,
 *    by camera type and car) when the boost ends. The camera keeps its own in
 *    c[slot * 0x2F - 0x2A] (sub_0008884B); the climb is in c[slot * 0x2F - 0x27].
 *  - Widescreen widens across by 4/3 and leaves up as it is: more of the world
 *    at the sides, the same height, drawn squeezed into the 640x480 frame for
 *    the engine to show 16:9 (d3d8_mods_set_anamorphic).
 *
 * The pair each view was last given by the game is kept, so a change on the
 * Mods page reshapes every view at once (burnout_camera_refresh): a paused race
 * calls none of the camera modes.
 */

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "xinput_xbox.h"            /* windows.h, before the register aliases */
#include "d3d8_mods.h"
#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_funcs.h"

#define CAM0            0x00792BA0u  /* renderer 0x748030 + 0x4AB70 */
#define CAM_STRIDE      0x710u
#define CAMS            4
#define CAM_VIEW        0x3DCu       /* c[0xF7] */
#define VIEW_ACROSS     0x68u
#define VIEW_UP         0x6Cu
#define CAM_VA_RETURN   0x0001984Eu  /* sub_000197FD's own return address from sub_00025FDD */
#define ONE             0x00189664u  /* 1.0, the original's numerator for the inverses */
#define GUEST_OK(va)    ((va) >= 0x00010000u && (va) < 0x04000000u)
#define PI_F            3.14159265f

static float memf(uint32_t va)
{
    uint32_t u = GUEST_OK(va) ? MEM32(va) : 0;
    float f;
    memcpy(&f, &u, sizeof f);
    return f;
}

static void setf(uint32_t va, float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof u);
    if (GUEST_OK(va))
        MEM32(va) = u;
}

/* The views the game set, with the pair it gave each. */
typedef struct { uint32_t view; float across, up; } CamSeen;
static CamSeen g_seen[8];
static int g_seen_next;

static void remember(uint32_t view, float across, float up)
{
    int i;
    for (i = 0; i < 8; i++)
        if (g_seen[i].view == view)
            break;
    if (i == 8) {
        for (i = 0; i < 8 && g_seen[i].view; i++)
            ;
        if (i == 8)
            i = g_seen_next++ & 7;
    }
    g_seen[i].view = view;
    g_seen[i].across = across;
    g_seen[i].up = up;
}

/* The camera's own field of view, for a view one of the four cameras holds;
 * otherwise fov itself (none of it is boost). */
static float own_fov(uint32_t view, float fov)
{
    int i;
    for (i = 0; i < CAMS; i++) {
        uint32_t c = CAM0 + (uint32_t)i * CAM_STRIDE;
        int32_t slot = (int32_t)MEM32(c);
        float own;
        if (MEM32(c + CAM_VIEW) != view || slot < 0 || slot > 16)
            continue;
        own = memf(c + 4u * (uint32_t)(slot * 0x2F - 0x2A));
        return own >= 10.0f && own <= 170.0f ? own : fov;
    }
    return fov;
}

static void reshape(uint32_t view, float across, float up, float *a2, float *u2)
{
    float fov, own, past, want, s;
    *a2 = across;
    *u2 = up;
    if (!(across > 0.0f && across < 100.0f) || !(up > 0.0f && up < 100.0f))
        return;
    fov = 2.0f * atanf(across) * (180.0f / PI_F);
    own = own_fov(view, fov);
    past = fov > own ? fov - own : 0.0f;
    want = fov + (float)d3d8_mods_get(D3D8_MOD_FOV_OFFSET)
         + past * ((float)d3d8_mods_get(D3D8_MOD_FOV_BOOST) / 100.0f - 1.0f);
    if (want < 10.0f) want = 10.0f;
    if (want > 160.0f) want = 160.0f;
    s = tanf(want * 0.5f * (PI_F / 180.0f)) / across;
    *a2 = across * s * (d3d8_mods_widescreen() ? 4.0f / 3.0f : 1.0f);
    *u2 = up * s;
}

/* The original's body with the pair given: the tangents and their inverses
 * (1.0 / x on the FPU, stored as floats), then sub_00025FDD(view->+4) to
 * rebuild the projection, in a frame like the original's (push ebp, one local).
 * Entered with esp at a return address, as the original is; returns past it. */
static void store_frustum(uint32_t view, float across, float up)
{
    uint32_t entry_ebp = g_ebp, frame, sub;
    PUSH32(esp, entry_ebp);         /* push ebp */
    frame = esp;
    g_ebp = frame;
    PUSH32(esp, 0);                 /* push ecx: the local */
    setf(view + VIEW_ACROSS, across);
    setf(view + VIEW_UP, up);
    setf(view + 0x70u, (float)((double)memf(ONE) / (double)across));
    setf(view + 0x74u, (float)((double)memf(ONE) / (double)up));
    sub = MEM32(view + 4u);
    if (sub) {
        PUSH32(esp, sub);
        g_ebp = frame;
        PUSH32(esp, CAM_VA_RETURN);
        sub_00025FDD();
        esp = esp + 4;
    }
    eax = view;
    esp = frame;
    POP32(esp, g_ebp);              /* pop ebp */
    esp += 4;                       /* ret */
}

/* sub_000197FD(view, pair), defined by hand (recomp_manual.c): the game's own
 * pair is kept and reshaped, then stored. */
void burnout_camera_frustum(void)
{
    uint32_t view = MEM32(esp + 4), pair = MEM32(esp + 8);
    float across = memf(pair), up = memf(pair + 4), a2, u2;
    remember(view, across, up);
    reshape(view, across, up, &a2, &u2);
    store_frustum(view, a2, u2);
}

/* Whether one of the four cameras holds `view` now. A view the game set once
 * may be gone since: its memory is the game's again. Storing into it linked a
 * stale object into the game's list of projections to rebuild
 * (sub_00025FDD), and the game's next pass over that list called through
 * nothing (HeroGame test5: "[ICALL] Failed to resolve VA 0x00000000" after
 * every reshape of 4 views). */
static int held_by_camera(uint32_t view)
{
    int i;
    for (i = 0; i < CAMS; i++)
        if (MEM32(CAM0 + (uint32_t)i * CAM_STRIDE + CAM_VIEW) == view)
            return 1;
    return 0;
}

/* A change on the Mods page: every view a camera holds takes the new shape
 * now, from the pair the game last gave it; any other is reshaped when the
 * game next sets it. On the game's thread (the menu tick). */
void burnout_camera_refresh(void)
{
    uint32_t saved_eax = eax;
    int i, n = 0, gone = 0;
    for (i = 0; i < 8; i++) {
        float a2, u2;
        if (!GUEST_OK(g_seen[i].view))
            continue;
        if (!held_by_camera(g_seen[i].view)) {
            g_seen[i].view = 0;     /* gone, or another's: forget it */
            gone++;
            continue;
        }
        reshape(g_seen[i].view, g_seen[i].across, g_seen[i].up, &a2, &u2);
        PUSH32(esp, CAM_VA_RETURN); /* a return address for store_frustum to pop */
        store_frustum(g_seen[i].view, a2, u2);
        n++;
    }
    eax = saved_eax;
    fprintf(stderr, "[CAMERA] %d views reshaped (%d no longer a camera's): widescreen %d, field of view %+d,"
            " boost view %d%%\n", n, gone, d3d8_mods_widescreen(), d3d8_mods_get(D3D8_MOD_FOV_OFFSET),
            d3d8_mods_get(D3D8_MOD_FOV_BOOST));
}

/* XBOXRECOMP_CAMERA_TRACE=1: once a second, each of the four cameras: slot,
 * type (c[slot * 0x2F - 0x2E]), its own field of view, the climb (the race
 * camera's boost), and the frustum the game gave and the one set. */
void burnout_camera_trace(void)
{
    static int on = -1;
    static DWORD next;
    DWORD now;
    int i, k;
    if (on < 0) {
        const char *e = getenv("XBOXRECOMP_CAMERA_TRACE");
        on = e && *e == '1';
    }
    if (!on)
        return;
    now = GetTickCount();
    if ((LONG)(now - next) < 0)
        return;
    next = now + 1000;
    for (i = 0; i < CAMS; i++) {
        uint32_t c = CAM0 + (uint32_t)i * CAM_STRIDE;
        int32_t slot = (int32_t)MEM32(c);
        uint32_t view = MEM32(c + CAM_VIEW);
        float ga = 0.0f, gu = 0.0f;
        if (!GUEST_OK(view) || slot < 0 || slot > 16)
            continue;
        for (k = 0; k < 8; k++)
            if (g_seen[k].view == view) {
                ga = g_seen[k].across;
                gu = g_seen[k].up;
            }
        fprintf(stderr, "[CAMERA] %u ms cam %d slot %d type %d fov own %.1f now %.1f"
                " game %.4f/%.4f set %.4f/%.4f\n",
                (unsigned)now, i, (int)slot, (int)MEM32(c + 4u * (uint32_t)(slot * 0x2F - 0x2E)),
                memf(c + 4u * (uint32_t)(slot * 0x2F - 0x2A)), memf(c + 4u * (uint32_t)(slot * 0x2F - 0x27)),
                ga, gu, memf(view + VIEW_ACROSS), memf(view + VIEW_UP));
    }
}
