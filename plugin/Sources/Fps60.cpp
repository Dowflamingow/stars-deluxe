#include "Fps60.hpp"

#include <CTRPluginFramework.hpp>
#include <cstring>
#include <cstdlib>
#include <cstdio>

#include "ActionQueue.hpp"
#include "Where.hpp"

// Read by the asm below (game threads): 0 stock step, 1 whole steps on even vblanks only,
// 2 half steps. And the rotation-wrap fix's switch and counter.
extern "C" volatile u32 g_fps60Step = 0;
extern "C" volatile u32 g_rotFixOn = 1;
extern "C" volatile u32 g_shortLoopWhole = 1;
// Per animation class (by the caller of UpdateFrame): bit set = whole steps on even vblanks
// instead of half steps. Groups: 0 <0x370000, 1 <0x374000, 2 <0x374E00, 3 <0x375400,
// 4 <0x375800, 5 <0x376000, 6 the rest.
extern "C" volatile u32 g_altGroups = 0;
// The main skeleton update (class 0) passes the model's animation controller in r6: the last 16
// seen (diagnostics). A model's controllers sit inside its own 0x20000 block, and the player's move
// model points at its block (+0x20). With g_npcWhole set, every skeleton outside the player's block
// takes whole steps on even vblanks: NPC idles flicked an arm for a frame at half steps while the
// player walked (testers, 1 Dec; Route 1, Iki Town gate); the player keeps smooth half steps.
extern "C" volatile u32 g_ctlSeen[16] = {};
extern "C" volatile u32 g_ctlSeenIdx = 0;
extern "C" volatile u32 g_playerCtl = 0, g_npcWhole = 0;   // off since the bulge fix (1 Dec): NPCs at 60 too
// The NPCs' model blocks (each person's move model +0x20, not the player's), refreshed every frame.
extern "C" volatile u32 g_npcBlocks[34] = {};
extern "C" volatile u32 g_npcBlockCount = 0;
// Test (`fps60mode npc alpha4`): alpha.4's rule, whole steps for everything outside the player's block.
extern "C" volatile u32 g_npcAlpha4 = 0;
// Test (`fps60mode joints on|off|show`): per curve, the values of the last three updates; an
// update whose value leaves both neighbours (A-B-A) is recorded with its curve, channel and t.
extern "C" volatile u32 g_jointLog = 0;
// Bulge fix (`fps60mode bulge on|off|LIMIT`): see Fps60RotFix, label 12.
extern "C" volatile u32 g_bulgeFixOn = 1, g_bulgeHits = 0;
extern "C" volatile float g_bulgeLimit = 0.12f;
namespace
{
    struct CurveHist { u32 curve, vblank; float v[3]; float t; u8 n; u8 channel; };
    struct Spike { u32 curve, vblank; u8 channel; float a, b, c, t; };
    CurveHist s_hist[2048];
    Spike s_spikes[24];
    u32 s_spikeCount = 0, s_logCalls = 0;
}
extern "C" void Fps60LogCurve(u32 curve, u32 valueBits, u32 channel, u32 tBits)
{
    float value, t;
    std::memcpy(&value, &valueBits, 4);
    std::memcpy(&t, &tBits, 4);
    s_logCalls++;
    u32 vb = 0;
    {
        const u32 gm = *(volatile u32 *)0x006A59C4;
        if (gm) vb = *(volatile u32 *)(gm + 0xC);
    }
    u32 h = ((curve >> 2) * 2654435761u) & 2047;
    for (u32 probe = 0; probe < 8; probe++, h = (h + 1) & 2047)
    {
        CurveHist &e = s_hist[h];
        if (e.curve != curve && e.curve != 0)
            continue;
        if (e.curve == 0) { e.curve = curve; e.n = 0; e.vblank = vb - 1; }
        if (e.vblank == vb)
            return;                              // the same update (another model sharing the clip)
        e.vblank = vb;
        e.v[0] = e.v[1]; e.v[1] = e.v[2]; e.v[2] = value; e.channel = (u8)channel;
        if (e.n < 3) { e.n++; e.t = t; return; }
        const float a = e.v[0], b = e.v[1], c = e.v[2];
        const float d1 = b > a ? b - a : a - b, d2 = c > b ? c - b : b - c, d3 = c > a ? c - a : a - c;
        const float lo = d1 < d2 ? d1 : d2;
        if (lo > 0.15f && d3 < 0.35f * lo)
        {
            Spike &sp = s_spikes[s_spikeCount % 24];
            sp.curve = curve; sp.vblank = vb; sp.channel = (u8)channel; sp.a = a; sp.b = b; sp.c = c; sp.t = e.t;
            s_spikeCount++;
        }
        e.t = t;
        return;
    }
}

// Loop seam fix (`fps60mode seam on|off`): see Fps60AnimStep.
extern "C" volatile u32 g_loopSeamFix = 0, g_loopSeamHits = 0;
// The skeleton update's animation blend (0x36F05C: elapsed +0x78 += step +0x7C until the blend length
// +0x74, then the two animation sets swap) advanced by the full step at 60 while the frames advance
// by half: transitions ran at twice the speed against the poses. `fps60mode blend half|full`.
extern "C" volatile u32 g_blendHalf = 0, g_blendHits = 0;
extern "C" volatile u32 g_groupCalls[7] = {};
// Curves evaluated through the game's curve table (0x6A5BE0: other animation classes): the same
// whole-frame hold for jumps between Lo and Hi (an angle wrapping by a full turn).
extern "C" volatile u32 g_curveFixOn = 1, g_curveFixHits = 0;
extern "C" volatile float g_curveFixLo = 4.5f, g_curveFixHi = 8.0f;
extern "C" volatile u32 g_rotFixHits = 0;
// Euler flip (see Fps60RotJoint): per joint, rotation channels that jumped over g_flipLimit.
extern "C" volatile u32 g_rotBig = 0, g_flipHits = 0;
extern "C" volatile float g_flipLimit = 2.5f;
extern "C" volatile float g_rotFixLimit = 3.14159265f;         // radians per whole frame: over this a channel wrapped or the
                                                          // joint's Euler angles flipped to the equivalent set (a 180° turn:
                                                          // two channels jump by ~pi; blended, the body lay on its side)
extern "C" volatile u32 g_rotFixMask = 0x1F8;             // channels it applies to (3-5 rotation, 6-8 scale: a scale that
                                                          // jumps (a part switched on or off, Route 1 NPC idles) would
                                                          // flick for a frame at half steps; testers, 1 Dec)
extern "C" volatile u32 g_rotFixByChannel[10] = {};
// Per joint (one call of the evaluator): the rotation channels' values at the whole frame before,
// which of them were set, and whether any of them wrapped.
extern "C" volatile float g_rotV0[3] = {};
extern "C" volatile u32 g_rotHave = 0, g_rotFlag = 0;

// Patch A's step and the rotation-wrap fix, in ARM code the game jumps to (through the caves
// in Fps60.cpp). See InstallPatch for why.
__asm__(R"(
    .section .text.fps60asm, "ax", %progbits
    .arm
    .align 2
    .global Fps60AnimStep
Fps60AnimStep:                          @ replaces 0x36B7AC: vldr s1,[r0,#4] (the step)
    vldr    s1, [r0, #4]
    ldr     r1, =g_fps60Step
    ldr     r1, [r1]
    cmp     r1, #0
    beq     1f
    cmp     r1, #2
    beq     2f
    ldr     r1, =0x006A59C4             @ GameManager*
    ldr     r1, [r1]
    ldr     r1, [r1, #0xC]              @ vblank count
    tst     r1, #1
    vsubne.f32 s1, s1, s1               @ odd vblank: no step
    b       1f
2:  push    {r2}
    mov     r2, #6
    cmp     lr, #0x00370000
    movlo   r2, #0
    blo     3f
    cmp     lr, #0x00374000
    movlo   r2, #1
    blo     3f
    ldr     r12, =0x00374E00
    cmp     lr, r12
    movlo   r2, #2
    blo     3f
    ldr     r12, =0x00375400
    cmp     lr, r12
    movlo   r2, #3
    blo     3f
    ldr     r12, =0x00375800
    cmp     lr, r12
    movlo   r2, #4
    blo     3f
    ldr     r12, =0x00376000
    cmp     lr, r12
    movlo   r2, #5
3:  ldr     r12, =g_groupCalls
    ldr     r1, [r12, r2, lsl #2]
    add     r1, r1, #1
    str     r1, [r12, r2, lsl #2]
    cmp     r2, #0
    bne     7f
    ldr     r12, =g_ctlSeenIdx
    ldr     r1, [r12]
    add     r1, r1, #1
    str     r1, [r12]
    and     r1, r1, #15
    ldr     r12, =g_ctlSeen
    str     r6, [r12, r1, lsl #2]
    ldr     r1, =g_npcWhole
    ldr     r1, [r1]
    cmp     r1, #0
    beq     7f
    ldr     r1, =g_npcAlpha4
    ldr     r1, [r1]
    cmp     r1, #0
    beq     10f
    ldr     r1, =g_playerCtl
    ldr     r1, [r1]
    cmp     r1, #0
    beq     7f
    sub     r1, r6, r1
    cmp     r1, #0x20000
    blo     7f
    pop     {r2}
    b       5f
10: push    {r3}
    ldr     r12, =g_npcBlockCount
    ldr     r3, [r12]
    ldr     r12, =g_npcBlocks
8:  subs    r3, r3, #1
    bmi     9f                          @ in no NPC's block (the player, her parts, scenery): half steps
    ldr     r1, [r12, r3, lsl #2]
    sub     r1, r6, r1
    cmp     r1, #0x20000
    bhs     8b
    pop     {r3}
    pop     {r2}
    b       5f                          @ an NPC's skeleton: whole steps on even vblanks
9:  pop     {r3}
7:
    ldr     r1, =g_altGroups            @ classes set to whole steps (see g_altGroups)
    ldr     r1, [r1]
    mov     r12, #1
    tst     r1, r12, lsl r2
    pop     {r2}
    beq     6f
5:  ldr     r1, =0x006A59C4             @ this class: whole steps on even vblanks
    ldr     r1, [r1]
    ldr     r1, [r1, #0xC]
    tst     r1, #1
    vsubne.f32 s1, s1, s1
    b       1f
6:  ldr     r1, =g_shortLoopWhole       @ a loop of a frame or less (a held pose): whole steps,
    ldr     r1, [r1]                    @ so it is only ever sampled at its first frame
    cmp     r1, #0
    beq     4f
    ldrb    r1, [r0, #0x14]             @ loop flag
    cmp     r1, #0
    beq     4f
    vldr    s2, [r0, #0x1C]             @ loop end
    vldr    s3, [r0, #0x18]             @ loop begin (s3 is loaded again after the return too)
    vsub.f32 s2, s2, s3
    vldr    s3, .Lone2
    vcmpe.f32 s2, s3
    vmrs    APSR_nzcv, fpscr
    ble     1f
4:  vldr    s2, .Lhalf                  @ s2 is loaded again right after the return
    vmul.f32 s1, s1, s2
    ldr     r1, =g_loopSeamFix          @ a looping animation's last whole frame: step straight to the
    ldr     r1, [r1]                    @ loop end (it wraps to the start) instead of sampling between
    cmp     r1, #0                      @ the last key and the end, where the curves extrapolate and a
    beq     1f                          @ joint overshoots for one frame (player forearm, NPC arms)
    ldrb    r1, [r0, #0x14]             @ loop flag
    cmp     r1, #0
    beq     1f
    vcmpe.f32 s1, #0
    vmrs    APSR_nzcv, fpscr
    ble     1f
    vldr    s2, [r0, #8]                @ frame
    vadd.f32 s2, s2, s1                 @ frame after this step
    vldr    s3, [r0, #0x1C]             @ loop end (s3 is loaded again after the return)
    vcmpe.f32 s2, s3
    vmrs    APSR_nzcv, fpscr
    bge     1f                          @ wraps anyway
    vldr    s0, .Lone2                  @ s0 is written after the return before any use
    vsub.f32 s0, s3, s0                 @ the last key: end - 1
    vcmpe.f32 s2, s0
    vmrs    APSR_nzcv, fpscr
    ble     1f
    ldr     r1, =g_loopSeamHits
    ldr     r12, [r1]
    add     r12, r12, #1
    str     r12, [r1]
    vldr    s2, [r0, #8]
    vsub.f32 s1, s3, s2                 @ step = end - frame: lands on the end, wraps to the start
1:  ldr     pc, =0x0036B7B0
.Lhalf: .float 0.5
.Lone2: .float 1.0

    .global Fps60BlendStep
Fps60BlendStep:                         @ replaces 0x36F08C: vadd.f32 s2,s2,s3 (blend elapsed += step)
    ldr     r1, =g_blendHalf
    ldr     r1, [r1]
    cmp     r1, #0
    beq     1f
    ldr     r1, =g_fps60Step
    ldr     r1, [r1]
    cmp     r1, #0
    beq     1f                          @ 60 not on: the game's own step
    ldr     r1, =g_blendHits
    ldr     r12, [r1]
    add     r12, r12, #1
    str     r12, [r1]
    vldr    s4, .Lhalf3
    vmul.f32 s3, s3, s4
1:  vadd.f32 s2, s2, s3
    ldr     pc, =0x0036F090
.Lhalf3: .float 0.5

    .global Fps60RotFixB
Fps60RotFixB:                           @ replaces 0x36C734: vstr s3,[r1]
    mov     r12, r1
    ldr     r3, =0x0036C738
    b       Fps60RotFix
    .global Fps60RotFixC
Fps60RotFixC:                           @ replaces 0x36C7AC: vstr s3,[r2]
    mov     r12, r2
    ldr     r3, =0x0036C7B0
@ In: s3 the curve's value at t = s0 (frames since its segment began), r9 the curve
@ (+40 d, +44 c, +60 a, +64 b: ((a t + b) t + c) t + d), r7 the channel (3-5 rotation).
Fps60RotFix:
    ldr     r0, =g_rotFixOn
    ldr     r0, [r0]
    cmp     r0, #0
    beq     9f
    cmp     r7, #9
    bhi     9f
    ldr     r0, =g_rotFixMask
    ldr     r0, [r0]
    mov     r1, #1
    tst     r0, r1, lsl r7
    beq     9f                          @ not a channel it applies to
    vcvt.s32.f32 s4, s0
    vcvt.f32.s32 s4, s4                 @ t0 = whole frames
    vsub.f32 s5, s0, s4
    vcmp.f32 s5, #0
    vmrs    APSR_nzcv, fpscr
    beq     9f                          @ on a whole frame: as stored
    vldr    s6, [r9, #60]
    vldr    s7, [r9, #64]
    vmov.f32 s1, s7
    vmla.f32 s1, s4, s6
    vldr    s2, [r9, #44]
    vmla.f32 s2, s4, s1
    vldr    s1, [r9, #40]
    vmla.f32 s1, s4, s2                 @ s1 = value at t0
    sub     r0, r7, #3
    cmp     r0, #2
    bhi     3f                          @ only rotation channels are kept per joint
    ldr     r1, =g_rotV0
    add     r1, r1, r0, lsl #2
    vstr    s1, [r1]
    ldr     r1, =g_rotHave
    mov     r2, #1
    mov     r2, r2, lsl r0
    ldr     r0, [r1]
    orr     r0, r0, r2
    str     r0, [r1]
3:
    vldr    s2, .Lone
    vadd.f32 s4, s4, s2                 @ t0 + 1
    vmov.f32 s2, s7
    vmla.f32 s2, s4, s6
    vldr    s6, [r9, #44]
    vmla.f32 s6, s4, s2
    vldr    s2, [r9, #40]
    vmla.f32 s2, s4, s6                 @ s2 = value at t0 + 1
    vsub.f32 s6, s2, s1
    vabs.f32 s6, s6
    sub     r0, r7, #3                  @ a rotation channel jumping by over g_flipLimit: counted per
    cmp     r0, #2                      @ joint; two or more at once is the joint's Euler angles
    bhi     13f                         @ flipping to the equivalent set (a 180-degree turn), see
    ldr     r0, =g_flipLimit            @ Fps60RotJoint
    vldr    s4, [r0]
    vcmpe.f32 s6, s4
    vmrs    APSR_nzcv, fpscr
    ble     13f
    ldr     r0, =g_rotBig
    ldr     r1, [r0]
    add     r1, r1, #1
    str     r1, [r0]
13: ldr     r0, =g_rotFixLimit
    vldr    s7, [r0]
    vcmpe.f32 s6, s7
    vmrs    APSR_nzcv, fpscr
    ble     12f
    ldr     r0, =g_rotFlag              @ the joint's rotation is put back whole (Fps60RotJoint)
    mov     r1, #1
    str     r1, [r0]
    vmov.f32 s3, s1                     @ a jump of over half a turn in one frame is a wrap:
    ldr     r0, =g_rotFixHits           @ keep the whole frame's value, not the blend
    ldr     r1, [r0]
    add     r1, r1, #1
    str     r1, [r0]
    ldr     r0, =g_rotFixByChannel
    ldr     r1, [r0, r7, lsl #2]
    add     r1, r1, #1
    str     r1, [r0, r7, lsl #2]
    b       9f
12: ldr     r0, =g_bulgeFixOn           @ a curve bulging away from the straight line between its two
    ldr     r0, [r0]                    @ whole frames (steep tangents next to a full-turn key, the
    cmp     r0, #0                      @ player's forearm and NPC arms: 22.5 degrees for one frame):
    beq     9f                          @ the straight line instead
    vsub.f32 s6, s2, s1
    vmul.f32 s6, s6, s5
    vadd.f32 s6, s6, s1                 @ s6 = the whole frames' straight line at this t
    vsub.f32 s7, s3, s6
    vabs.f32 s7, s7
    ldr     r0, =g_bulgeLimit
    vldr    s4, [r0]
    vcmpe.f32 s7, s4
    vmrs    APSR_nzcv, fpscr
    ble     9f
    vmov.f32 s3, s6
    ldr     r0, =g_bulgeHits
    ldr     r1, [r0]
    add     r1, r1, #1
    str     r1, [r0]
9:  ldr     r0, =g_jointLog             @ test: log one-update spikes per curve (Fps60LogCurve), after the fixes
    ldr     r0, [r0]
    cmp     r0, #0
    beq     11f
    push    {r0-r3, r12, lr}
    vpush   {d0-d7}
    mov     r0, r9
    vmov    r1, s3
    mov     r2, r7
    vmov    r3, s0
    bl      Fps60LogCurve
    vpop    {d0-d7}
    pop     {r0-r3, r12, lr}
11: vstr    s3, [r12]
    bx      r3
.Lone: .float 1.0

@ Wrappers for the curve table's cubic evaluators (0x369848 type 4, 0x369804 type 5):
@ in r0 the curve, r1 the output, s0 the frame.
    .global Fps60CurveB
Fps60CurveB:
    push    {r4, r5, r6, lr}
    vpush   {d8}
    mov     r4, r0
    mov     r5, r1
    vmov.f32 s16, s0
    ldr     r12, =0x00369848
    blx     r12
    b       5f
    .global Fps60CurveC
Fps60CurveC:
    push    {r4, r5, r6, lr}
    vpush   {d8}
    mov     r4, r0
    mov     r5, r1
    vmov.f32 s16, s0
    ldr     r12, =0x00369804
    blx     r12
5:  ldr     r0, =g_curveFixOn
    ldr     r0, [r0]
    cmp     r0, #0
    beq     7f
    ldrh    r0, [r4, #38]
    vmov    s4, r0
    vcvt.f32.u32 s4, s4
    vsub.f32 s0, s16, s4                @ t
    vcvt.s32.f32 s4, s0
    vcvt.f32.s32 s4, s4                 @ t0
    vsub.f32 s5, s0, s4
    vcmp.f32 s5, #0
    vmrs    APSR_nzcv, fpscr
    beq     7f
    vldr    s6, [r4, #60]
    vldr    s7, [r4, #64]
    vmov.f32 s1, s7
    vmla.f32 s1, s4, s6
    vldr    s2, [r4, #44]
    vmla.f32 s2, s4, s1
    vldr    s1, [r4, #40]
    vmla.f32 s1, s4, s2                 @ value at t0
    vldr    s2, .Lone3
    vadd.f32 s4, s4, s2
    vmov.f32 s2, s7
    vmla.f32 s2, s4, s6
    vldr    s6, [r4, #44]
    vmla.f32 s6, s4, s2
    vldr    s2, [r4, #40]
    vmla.f32 s2, s4, s6                 @ value at t0 + 1
    vsub.f32 s6, s2, s1
    vabs.f32 s6, s6
    ldr     r0, =g_curveFixLo
    vldr    s7, [r0]
    vcmpe.f32 s6, s7
    vmrs    APSR_nzcv, fpscr
    ble     7f
    ldr     r0, =g_curveFixHi
    vldr    s7, [r0]
    vcmpe.f32 s6, s7
    vmrs    APSR_nzcv, fpscr
    bge     7f
    vldr    s7, .Lturn                  @ and only an angle: both whole frames' values within a
    vabs.f32 s6, s1                     @ turn of zero. A translation (a ledge jump's root height,
    vcmpe.f32 s6, s7                    @ rising 4.5-8 a frame) was held for a frame mid-arc.
    vmrs    APSR_nzcv, fpscr
    bgt     7f
    vabs.f32 s6, s2
    vcmpe.f32 s6, s7
    vmrs    APSR_nzcv, fpscr
    bgt     7f
    vstr    s1, [r5]                    @ a full-turn wrap: the whole frame's value
    ldr     r0, =g_curveFixHits
    ldr     r1, [r0]
    add     r1, r1, #1
    str     r1, [r0]
7:  vpop    {d8}
    pop     {r4, r5, r6, pc}
.Lone3: .float 1.0
.Lturn: .float 6.6

    .global Fps60RotJoint
Fps60RotJoint:                          @ replaces 0x36C7BC: ldrb r0,[r4,#813] (after the curve loops)
    ldr     r0, =g_rotFlag
    ldr     r1, [r0]
    cmp     r1, #0
    bne     14f
    ldr     r2, =g_rotBig               @ no wrap, but two or more rotation channels jumped by over
    ldr     r2, [r2]                    @ g_flipLimit together: an Euler flip; blended, the body lay
    cmp     r2, #2                      @ on its side for a frame on a 180-degree turn (tester, Mac)
    blt     8f
    ldr     r2, =g_flipHits
    ldr     r1, [r2]
    add     r1, r1, #1
    str     r1, [r2]
14: mov     r1, #0
    str     r1, [r0]
    ldr     r0, =g_rotHave              @ one rotation channel wrapped: all of the joint's rotation
    ldr     r1, [r0]                    @ channels take their whole-frame values (a mix of held and
    ldr     r2, =g_rotV0                @ blended axes is a wrong pose of its own)
    tst     r1, #1
    vldrne  s0, [r2]
    vstrne  s0, [r5, #24]
    tst     r1, #2
    vldrne  s0, [r2, #4]
    vstrne  s0, [r5, #28]
    tst     r1, #4
    vldrne  s0, [r2, #8]
    vstrne  s0, [r5, #32]
8:  ldr     r0, =g_rotHave
    mov     r1, #0
    str     r1, [r0]
    ldr     r0, =g_rotBig
    str     r1, [r0]
    ldrb    r0, [r4, #813]
    ldr     pc, =0x0036C7C0
    .ltorg

    .global Fps60RailStep
Fps60RailStep:                          @ replaces FieldRo 0x6FE418: ldr r1,[r0,#228] (rail advance;
    ldr     r1, =0x006A59C4             @ s0 = distance this frame). At the engine's 60 mode the
    ldr     r1, [r1]                    @ distance is halved: birds and other rail movers keep
    cmp     r1, #0                      @ their 30 fps speed in real time.
    beq     1f
    ldrb    r1, [r1, #9]                @ GameManager m_FrameMode: 0 = 60
    cmp     r1, #0
    bne     1f
    vpush   {s1}
    ldr     r1, =0x3F000000             @ 0.5f
    vmov    s1, r1
    vmul.f32 s0, s0, s1
    vpop    {s1}
1:  ldr     r1, [r0, #228]
    ldr     pc, =0x006FE41C
    .ltorg

    .global Fps60JumpFrames
Fps60JumpFrames:                        @ replaces FieldRo 0x764084: strh r0,[r4] (a ledge jump's
    ldr     r1, =0x006A59C4             @ frame count, from the jump animation's length: each update
    ldr     r1, [r1]                    @ moves the player 1/count of the way). At the engine's 60
    cmp     r1, #0                      @ mode the animation plays at half steps, so the count is
    beq     1f                          @ doubled: at 60 the move ended halfway up the arc and the
    ldrb    r1, [r1, #9]                @ player dropped to the landing spot in one frame
    cmp     r1, #0                      @ (Tiñin, beta.7: "looks like you teleport to the ground").
    lsleq   r0, r0, #1
1:  strh    r0, [r4]
    ldr     pc, =0x00764088
    .ltorg

    .global Fps60JumpRoot
Fps60JumpRoot:                          @ replaces 0x3AAC34: vldr s17,[sp,#56] (the character's
    vldr    s17, [sp, #56]              @ forward root motion this update: one animation frame's
    ldr     r1, =0x006A59C4             @ worth, whatever the step). Walking scales it by the move
    ldr     r1, [r1]                    @ table's speed (halved at 60); a ledge jump (jump object
    cmp     r1, #0                      @ +0x1F0, type 6) doesn't, so at 60 it went twice as far
    beq     1f                          @ per frame. Halved there.
    ldrb    r1, [r1, #9]
    cmp     r1, #0
    bne     1f
    ldrb    r1, [r4, #0x1F4]
    cmp     r1, #6
    bne     1f
    ldr     r1, [r4, #0xE4]             @ only while the jump runs this update (+0xE0, copied to
    cmp     r1, #0                      @ +0xE4 before the jump object steps; cleared when it ends):
    beq     1f                          @ the type stays 6 after landing, and halving then left the
                                        @ player at half speed until a talk reset it (PuggyPup, beta.8)
    vpush   {s2}
    ldr     r1, =0x3F000000             @ 0.5f
    vmov    s2, r1
    vmul.f32 s17, s17, s2
    vpop    {s2}
1:  ldr     pc, =0x003AAC38
    .ltorg
    .text
)");
extern "C" void Fps60AnimStep(void);
extern "C" void Fps60BlendStep(void);
extern "C" void Fps60RotFixB(void);
extern "C" void Fps60RotFixC(void);
extern "C" void Fps60RotJoint(void);
extern "C" void Fps60CurveB(void);
extern "C" void Fps60CurveC(void);
extern "C" void Fps60RailStep(void);
extern "C" void Fps60JumpFrames(void);
extern "C" void Fps60JumpRoot(void);

namespace OneScreen
{
    using namespace CTRPluginFramework;

    // Ultra Sun / Ultra Moon v1.2 (docs/research/60fps-notes.md).
    static const u32 GameManagerPtr = 0x006A59C4;   // GameSys::GameManager singleton
    static const u32 ReqFrameMode = 8, FrameMode = 9;   // bytes: 0 = 60, 1 = 30, request 2 = none
    static const u32 AnimUpdate = 0x0036B7AC;       // AnimationSlot::UpdateFrame: vldr s1,[r0,#4]
    static const u32 AnimUpdateWord = 0xEDD00A01;
    static const u32 Cave = 0x005BB820;             // zero padding at the end of .text
    static const u32 PlayerMoveTable = 0x168, VtMoveTable = 0x0064C3D8;
    static const u32 TableFirst = 0x220, TableStride = 0x210, TableEntries = 27;
    static const float RunSpeed60 = 0.4839f;        // entries 9-11: half of 1.2, less the run clamp

    static float s_scale = 1.0f;        // the animation rate (status and diagnostics): 0.5 while on
    static u32 s_alternate = 3;         // the step mode while 60 is on: 2 half, 1 alternate, 3 by movement
    // Mode 3: half steps (smooth limbs) while the player moves, whole steps on even vblanks while
    // standing (the idle pose flickered with half steps: the left arm, owner's playtest 28 Nov).
    static u32 s_stillFrames = 0;
    static bool s_playerSteady = false;    // fps60_player = steady (Fps60SetPlayerSteady)
    static u32 StepFor(u32 mode)
    {
        if (mode != 3) return mode;
        const WhereState where = ReadWhere();
        float vx = 0, vz = 0;
        if (where.player != 0)
        {
            Process::ReadFloat(where.player + 0x11C, vx);
            Process::ReadFloat(where.player + 0x124, vz);
        }
        const bool moving = (vx > 0.05f || vx < -0.05f || vz > 0.05f || vz < -0.05f);
        s_stillFrames = moving ? 0 : s_stillFrames + 1;
        return s_stillFrames < 8 ? 2 : 1;      // a few frames' grace at a stop
    }
    static bool s_patched = false, s_patchFailed = false;
    static bool s_on = false;
    static bool s_jumpOn = true;     // debug: `fps60mode jump off`
    static u32 s_table = 0;
    static float s_saved[TableEntries];
    static u32 s_switches = 0;
    // Test overrides (`fps60test`): -1 = none.
    static float s_testScale = -1.0f;
    static int s_testMode = -1;

    static u32 Branch(u32 from, u32 to)
    {
        return 0xEA000000 | (((to - from - 8) >> 2) & 0x00FFFFFF);
    }

    // svc 0x94 InvalidateEntireInstructionCache. On the emulator this drops the JIT's compiled
    // copies of game code; without it the patch only reaches code compiled after it (the NPC
    // and Pokemon animation path was already compiled, so those kept running at 2x in 60).
    static void InvalidateCode(void)
    {
        __asm__ volatile("svc 0x94" ::: "r0", "memory");
    }

    // Patch A: UpdateFrame's step (0x36B7AC). At 60 the game's animations must still advance at
    // their 30 rate: half a frame per update. That gave the female player's left arm a wrong pose on
    // every half frame (owner, 28 Nov), so whole steps on even vblanks were used instead (no
    // jitter, but limbs then move at 30 under a 60 camera: "choppy", owner, 28 Nov night).
    // The cause, found in the curve evaluator (0x36C62C): a joint's rotation channels are cubic
    // curves through per-frame keys; where a rotation wraps (+179 to -179 degrees, or a rotation
    // vector flipping) between two keys, the curve between them swings through the other way, so
    // only fractional frames are wrong. The fix at the two places it stores a curve's value
    // (0x36C734, 0x36C7AC): for rotation channels at a fractional frame, if the values at the
    // whole frames on both sides differ by over half a turn, keep the earlier whole frame's value.
    // So half steps are right again (g_fps60Step 2), smooth at 60.
    // Caves (zero padding at the end of .text): "ldr pc,[pc,#-4]; .word target" to the asm above.
    static const u32 CaveWords = 16;
    static const u32 BlendStep = 0x0036F08C, BlendStepWord = 0xEE311A21;  // vadd.f32 s2,s2,s3
    static const u32 JumpRoot = 0x003AAC34, JumpRootWord = 0xEDDD8A0E;     // vldr s17,[sp,#56]
    static const u32 RotJoint = 0x0036C7BC, RotJointWord = 0xE5D4032D;       // ldrb r0,[r4,#813]
    static const u32 RotStoreB = 0x0036C734, RotStoreBWord = 0xEDC11A00;   // vstr s3,[r1]
    static const u32 RotStoreC = 0x0036C7AC, RotStoreCWord = 0xEDC21A00;   // vstr s3,[r2]
    static bool InstallPatch(void)
    {
        if (s_patched) return true;
        if (s_patchFailed) return false;
        s_patchFailed = true;
        if (!Process::CheckAddress(AnimUpdate, MEMPERM_READ) || !Process::CheckAddress(Cave + CaveWords * 4 - 1, MEMPERM_READ))
            return false;
        if (*(const u32 *)AnimUpdate != AnimUpdateWord || *(const u32 *)RotStoreB != RotStoreBWord
            || *(const u32 *)RotStoreC != RotStoreCWord || *(const u32 *)RotJoint != RotJointWord)
            return false;
        for (u32 i = 0; i < CaveWords * 4; i += 4)
            if (*(const u32 *)(Cave + i) != 0)
                return false;
        const u32 cave[CaveWords] = { 0xE51FF004, (u32)&Fps60AnimStep,    // ldr pc,[pc,#-4]
                                      0xE51FF004, (u32)&Fps60RotFixB,
                                      0xE51FF004, (u32)&Fps60RotFixC,
                                      0xE51FF004, (u32)&Fps60RotJoint,
                                      0xE51FF004, (u32)&Fps60RailStep,
                                      0xE51FF004, (u32)&Fps60BlendStep,
                                      0xE51FF004, (u32)&Fps60JumpFrames,
                                      0xE51FF004, (u32)&Fps60JumpRoot };
        for (u32 i = 0; i < CaveWords; i++)
            if (!Process::Patch(Cave + i * 4, cave[i]))
                return false;
        if (!Process::Patch(AnimUpdate, Branch(AnimUpdate, Cave)) || !Process::Patch(RotStoreB, Branch(RotStoreB, Cave + 8))
            || !Process::Patch(RotStoreC, Branch(RotStoreC, Cave + 16)) || !Process::Patch(RotJoint, Branch(RotJoint, Cave + 24)))
            return false;
        if (*(const u32 *)BlendStep == BlendStepWord)
            Process::Patch(BlendStep, Branch(BlendStep, Cave + 40));
        if (s_jumpOn && *(const u32 *)JumpRoot == JumpRootWord)   // `jump off` stays off when 60 comes back on
            Process::Patch(JumpRoot, Branch(JumpRoot, Cave + 56));
        // The curve table (pointer-to-member pairs, type 4 and 5) in .data: our wrappers.
        static const u32 CurveTableB = 0x006A5C00, CurveTableC = 0x006A5C08;
        if (*(const u32 *)CurveTableB == 0x00369848 && *(const u32 *)CurveTableC == 0x00369804)
        {
            *(volatile u32 *)CurveTableB = (u32)&Fps60CurveB;
            *(volatile u32 *)CurveTableC = (u32)&Fps60CurveC;
        }
        InvalidateCode();
        s_patched = true;
        s_patchFailed = false;
        return true;
    }

    // The rail mover in FieldRo.cro (loaded at 0x6DF000; re-applied after every reload, as the
    // module is unloaded for battles): its first instruction branches to the cave's last slot.
    // Only if the module's code there is exactly what was disassembled.
    static const u32 RailStep = 0x006FE418;
    static const u32 RailWords[4] = { 0xE59010E4, 0xE3110008, 0x0A000000, 0xEAFFFFD6 };
    static u32 s_railPatches = 0;
    static bool s_railOn = true;     // debug: `fps60mode rail off`
    static void PatchRail(void)
    {
        if (!s_railOn || !s_patched || !Process::CheckAddress(RailStep, MEMPERM_READ) || !Process::CheckAddress(RailStep + 15, MEMPERM_READ))
            return;
        const u32 *w = (const u32 *)RailStep;
        if (w[0] == Branch(RailStep, Cave + 32) || w[1] != RailWords[1] || w[2] != RailWords[2] || w[3] != RailWords[3]
            || w[0] != RailWords[0])
            return;
        if (Process::Patch(RailStep, Branch(RailStep, Cave + 32)))
            s_railPatches++;
    }

    // The ledge jump in FieldRo (see Fps60JumpFrames): the store of its frame count branches to
    // the cave's seventh slot. Same rules as the rail patch.
    static const u32 JumpFrames = 0x00764084;
    static const u32 JumpWords[3] = { 0xE2846004, 0xE1C400B0, 0xE5950000 };   // at JumpFrames - 8, -0, +4
    static u32 s_jumpPatches = 0;
    static void PatchJump(void)
    {
        if (!s_jumpOn || !s_patched || !Process::CheckAddress(JumpFrames - 8, MEMPERM_READ) || !Process::CheckAddress(JumpFrames + 7, MEMPERM_READ))
            return;
        const u32 *w = (const u32 *)JumpFrames;
        if (w[0] != JumpWords[1] || w[-2] != JumpWords[0] || w[1] != JumpWords[2])
            return;
        if (Process::Patch(JumpFrames, Branch(JumpFrames, Cave + 48)))
            s_jumpPatches++;
    }

    static u32 Manager(void)
    {
        u32 gm = 0;
        if (!Process::Read32(GameManagerPtr, gm) || gm == 0 || !Process::CheckAddress(gm + 0x10, MEMPERM_READ | MEMPERM_WRITE))
            return 0;
        return gm;
    }

    static u32 MoveTable(void)
    {
        const WhereState where = ReadWhere();
        u32 table = 0, vtable = 0;
        if (where.player == 0 || !Process::Read32(where.player + PlayerMoveTable, table) || table == 0)
            return 0;
        if (!Process::Read32(table, vtable) || vtable != VtMoveTable)
            return 0;
        if (!Process::CheckAddress(table + TableFirst + TableEntries * TableStride, MEMPERM_READ | MEMPERM_WRITE))
            return 0;
        return table;
    }

    static void RestoreTable(void)
    {
        u32 vtable = 0;
        if (s_table != 0 && Process::Read32(s_table, vtable) && vtable == VtMoveTable)
            for (u32 i = 0; i < TableEntries; i++)
                *(float *)(s_table + TableFirst + i * TableStride) = s_saved[i];
        s_table = 0;
    }

    static int s_posTrace = 0;   // fps60mode trace N

    static bool ScaleTable(void)
    {
        const u32 table = MoveTable();
        if (table == 0) return false;
        for (u32 i = 0; i < TableEntries; i++)
        {
            float *speed = (float *)(table + TableFirst + i * TableStride);
            s_saved[i] = *speed;
            if (*speed <= 0.0f) continue;                    // unused entries (-1)
            *speed = i >= 9 && i <= 11 ? RunSpeed60 : *speed * 0.5f;
        }
        s_table = table;
        return true;
    }

    // Diagnostics: plugin frames where the frame rate and the speed settings disagree.
    // "slow": the game runs at 30 with the 60 settings in (half speed); "fast": it runs at
    // 60 without them (double speed).
    static u32 s_slowFrames = 0, s_fastFrames = 0, s_slowRun = 0, s_fastRun = 0, s_slowMax = 0, s_fastMax = 0;

    static void CountMismatch(u32 gm)
    {
        if (gm == 0) return;
        const u8 mode = *(const u8 *)(gm + FrameMode);
        const bool slow = mode != 0 && (s_scale < 1.0f || s_table != 0);
        const bool fast = mode == 0 && !s_on;
        s_slowRun = slow ? s_slowRun + 1 : 0;
        s_fastRun = fast ? s_fastRun + 1 : 0;
        s_slowFrames += slow;
        s_fastFrames += fast;
        if (s_slowRun > s_slowMax) s_slowMax = s_slowRun;
        if (s_fastRun > s_fastMax) s_fastMax = s_fastRun;
    }

    std::string Fps60Update(bool enabled, const std::string &scene, int fieldState)
    {
        CountMismatch(Manager());
        // Only while walking freely: events, menus, battles and everything else stay at 30,
        // because nothing but the player and model animation is rescaled.
        const bool want = enabled && scene == SceneField && fieldState == 0;
        const u32 gm = Manager();
        // Debug (ledge hops, tester 7 Dec): field state changes and sudden player moves while on.
        static int s_lastState = -2;
        static float s_px = 0, s_py = 0, s_pz = 0;
        std::string trace;
        if (enabled && scene == SceneField && fieldState != s_lastState)
        {
            trace = Utils::Format("fps60 trace: field state %d -> %d (%s)", s_lastState, fieldState, s_on ? "on" : "off");
            s_lastState = fieldState;
        }
        if (want && !s_on)
        {
            if (gm == 0 || !InstallPatch() || !ScaleTable())
                return {};
            s_scale = 0.5f;
            g_fps60Step = StepFor(s_playerSteady ? 1u : s_alternate);
            *(u8 *)(gm + ReqFrameMode) = 0;
            s_on = true;
            s_switches++;
            return (trace.empty() ? "" : trace + "\n") + "fps60: on (overworld free roam)";
        }
        if (!want && s_on)
        {
            s_scale = 1.0f;
            g_fps60Step = 0;
            RestoreTable();
            if (gm != 0 && *(const u8 *)(gm + FrameMode) == 0)
                *(u8 *)(gm + ReqFrameMode) = 1;
            s_on = false;
            return (trace.empty() ? "" : trace + "\n") + "fps60: off";
        }
        if (scene == SceneField)
            PatchRail();
            PatchJump();
        // Debug ("fps60mode trace N"): the player's position every plugin frame for N frames, at
        // 60 or 30, with the game's frame mode and the field state (ledge hops, 7 Dec).
        if (s_posTrace > 0 && scene == SceneField)
        {
            s_posTrace--;
            const WhereState w = ReadWhere();
            if (w.valid)
                trace += Utils::Format("%spos %.1f %.1f %.1f mode %u state %d vblank %lu", trace.empty() ? "" : "\n", (double)w.x, (double)w.y,
                                       (double)w.z, gm != 0 ? (unsigned)*(const u8 *)(gm + FrameMode) : 9u, fieldState,
                                       gm != 0 ? *(const u32 *)(gm + 0xC) : 0ul);
        }
        if (s_on && gm != 0)
        {
            {
                // The player's model block, for the NPC whole-step rule (see g_playerCtl).
                const WhereState where = ReadWhere();
                if (where.valid)
                {
                    const float dx = where.x - s_px, dy = where.y - s_py, dz = where.z - s_pz;
                    const float h = dx * dx + dz * dz;
                    if ((dy > 16.0f || dy < -16.0f || h > 90.0f * 90.0f) && h < 2000.0f * 2000.0f)
                        trace += Utils::Format("%sfps60 trace: player moved %.1f %.1f %.1f in a frame (at %.0f %.0f %.0f)",
                                               trace.empty() ? "" : "\n", (double)dx, (double)dy, (double)dz,
                                               (double)where.x, (double)where.y, (double)where.z);
                    s_px = where.x; s_py = where.y; s_pz = where.z;
                }
                u32 model = 0;
                if (where.player != 0)
                    Process::Read32(where.player + 0x20, model);
                g_playerCtl = (model & 0xF0000000) == 0x30000000 ? model : 0;
                // The people's blocks: move models 1..34 (0 is the player). Refreshed every 8th
                // frame, not every frame: ~70 checked reads cost 0.7 ms of the game's time per
                // frame (the "prof" command, Mac, 5 Dec), and the blocks only change when people
                // spawn or the map changes (the stale list then lasts at most 8 frames).
                static u32 s_npcScan = 0;
                if (s_npcScan++ % 8 == 0)
                {
                u32 gmp = 0, field = 0, manager = 0, n = 0;
                Process::Read32(0x006A59C4, gmp);
                if (gmp) Process::Read32(gmp + 0x24, field);
                if (field) Process::Read32(field + 0xCC, manager);
                u32 vt = 0;
                if (manager && Process::Read32(manager, vt) && vt == 0x0064C628)
                    for (u32 i = 1; i < 35 && n < 34; i++)
                    {
                        u32 m = 0, block = 0;
                        if (!Process::Read32(manager + 0x0C + i * 4, m) || m == 0 || !Process::Read32(m + 0x20, block))
                            continue;
                        if ((block & 0xF0000000) == 0x30000000 && block != model)
                            g_npcBlocks[n++] = block;
                    }
                g_npcBlockCount = n;
                }
            }
            // The engine resets the mode on a scene change; ask again if it dropped back.
            const int mode = s_testMode >= 0 ? s_testMode : 0;
            if (*(const u8 *)(gm + FrameMode) != mode && *(const u8 *)(gm + ReqFrameMode) == 2)
                *(u8 *)(gm + ReqFrameMode) = (u8)mode;
            // Test: a scale of 1 takes every step (the animation runs 2x).
            g_fps60Step = s_testScale >= 0.99f ? 0 : StepFor(s_playerSteady ? 1u : s_alternate);
            // A new player object (map change) has a fresh table.
            if (MoveTable() != s_table)
            {
                s_table = 0;
                ScaleTable();
            }
        }
        return trace;
    }

    std::string Fps60Test(float scale, int mode)
    {
        s_testScale = scale;
        s_testMode = mode;
        return Utils::Format("fps60test: scale %s, mode %s", scale < 0 ? "auto" : Utils::Format("%.2f", (double)scale).c_str(),
                             mode < 0 ? "auto" : (mode == 0 ? "60" : "30"));
    }

    void Fps60SetPlayerSteady(bool steady) { s_playerSteady = steady; }

    bool Fps60Active(void) { return s_on; }

    std::string Fps60StepMode(const std::string &mode)
    {
        if (mode == "table")
        {   // debug: the player's move table, first 16 words of each entry (floats; ints shown as #N)
            const u32 t = MoveTable();
            if (t == 0) return "fps60 table: none";
            std::string out = Utils::Format("fps60 table %08lX:", t);
            for (u32 i = 0; i < TableEntries; i++)
            {
                out += Utils::Format("\n  %2lu:", i);
                for (u32 k = 0; k < 16; k++)
                {
                    const u32 w = *(const u32 *)(t + TableFirst + i * TableStride + k * 4);
                    const float f = *(const float *)(t + TableFirst + i * TableStride + k * 4);
                    if (w < 0x10000) out += Utils::Format(" #%lu", w);
                    else out += Utils::Format(" %.3f", (double)f);
                }
            }
            return out;
        }
        if (mode.compare(0, 6, "trace ") == 0) { s_posTrace = std::atoi(mode.c_str() + 6); return Utils::Format("fps60 trace: %d frames", s_posTrace); }
        if (mode == "half") s_alternate = 2;
        else if (mode == "auto") s_alternate = 3;
        else if (mode == "alternate") s_alternate = 1;
        else if (mode == "fix on") g_rotFixOn = 1;
        else if (mode == "fix off") g_rotFixOn = 0;
        else if (mode == "loops whole") g_shortLoopWhole = 1;
        else if (mode.compare(0, 7, "groups ") == 0) g_altGroups = (u32)std::strtoul(mode.c_str() + 7, nullptr, 16);
        else if (mode == "curves on") g_curveFixOn = 1;
        else if (mode == "curves off") g_curveFixOn = 0;
        else if (mode.compare(0, 7, "curves ") == 0) std::sscanf(mode.c_str() + 7, "%f %f", (float *)&g_curveFixLo, (float *)&g_curveFixHi);
        else if (mode == "loops half") g_shortLoopWhole = 0;
        else if (mode == "npc whole") g_npcWhole = 1;
        else if (mode == "npc half") g_npcWhole = 0;
        else if (mode == "joints on") { std::memset((void *)s_hist, 0, sizeof(s_hist)); s_spikeCount = 0; s_logCalls = 0; g_jointLog = 1; }
        else if (mode == "joints off") g_jointLog = 0;
        else if (mode.compare(0, 5, "flip ") == 0) g_flipLimit = (float)std::atof(mode.c_str() + 5);
        else if (mode == "bulge on") g_bulgeFixOn = 1;
        else if (mode == "bulge off") g_bulgeFixOn = 0;
        else if (mode.compare(0, 6, "bulge ") == 0) g_bulgeLimit = (float)std::atof(mode.c_str() + 6);
        else if (mode == "joints show")
        {
            std::string out = Utils::Format("fps60 joints: %lu calls, %lu spikes (bulge %s %.2f, %lu fixed; flip %.2f, %lu joints held; wraps %lu):", s_logCalls, s_spikeCount,
                                            g_bulgeFixOn ? "on" : "off", (double)g_bulgeLimit, g_bulgeHits, (double)g_flipLimit, g_flipHits, g_rotFixHits);
            const u32 n = s_spikeCount < 24 ? s_spikeCount : 24;
            for (u32 i = 0; i < n; i++)
            {
                const Spike &sp = s_spikes[i];
                out += Utils::Format(" | curve %08lX ch %u vb %lu: %.3f %.3f %.3f (t %.2f)", sp.curve, sp.channel, sp.vblank,
                                     (double)sp.a, (double)sp.b, (double)sp.c, (double)sp.t);
            }
            return out;
        }
        else if (mode == "blend half") g_blendHalf = 1;
        else if (mode == "blend full") g_blendHalf = 0;
        else if (mode == "seam on") g_loopSeamFix = 1;
        else if (mode == "seam off") g_loopSeamFix = 0;
        else if (mode == "npc alpha4") g_npcAlpha4 = 1;
        else if (mode == "npc blocks") g_npcAlpha4 = 0;
        else if (mode == "slots")
        {
            // The player's class-0 controllers (recently seen, inside the player's block): their
            // active set's animation slots, each frame / step / loop flag / begin / end.
            std::string out = "fps60 slots:";
            u32 done[16] = {}; u32 nd = 0;
            for (int i = 0; i < 16; i++)
            {
                const u32 c = g_ctlSeen[i];
                if (c == 0 || g_playerCtl == 0 || c - g_playerCtl >= 0x20000) continue;
                bool seen = false;
                for (u32 k = 0; k < nd; k++) seen = seen || done[k] == c;
                if (seen) continue;
                done[nd++] = c;
                u32 set = 0, count = 0;
                Process::Read32(c + 0x70, set);
                set &= 1;
                Process::Read32(c + set * 52 + 0x38, count);
                float bt = 0, bl = 0;
                Process::ReadFloat(c + 0x78, bt);
                Process::ReadFloat(c + 0x74, bl);
                out += Utils::Format(" | ctl %08lX set %lu blend %.2f/%.2f slots %lu:", c, set, (double)bt, (double)bl, count);
                for (u32 j = 0; j < count && j < 8; j++)
                {
                    u32 slot = 0;
                    Process::Read32(c + set * 52 + 8 + j * 4, slot);
                    if (slot == 0) { out += " -"; continue; }
                    float step = 0, frame = 0, b0 = 0, b1 = 0; u32 flags = 0;
                    Process::ReadFloat(slot + 4, step); Process::ReadFloat(slot + 8, frame);
                    Process::Read32(slot + 0x14, flags);
                    Process::ReadFloat(slot + 0x18, b0); Process::ReadFloat(slot + 0x1C, b1);
                    out += Utils::Format(" [%08lX f %.2f s %.2f loop %lu %.1f-%.1f]", slot, (double)frame, (double)step, flags & 0xFF, (double)b0, (double)b1);
                }
            }
            return out;
        }
        else if (mode == "ctls")
        {
            std::string out = Utils::Format("fps60 controllers (player %08lX, %lu npc blocks, npc %s, seam %s %lu, blend %s %lu):", g_playerCtl, g_npcBlockCount, g_npcWhole ? "whole" : "half", g_loopSeamFix ? "on" : "off", g_loopSeamHits, g_blendHalf ? "half" : "full", g_blendHits);
            for (int i = 0; i < 16; i++) out += Utils::Format(" %08lX", g_ctlSeen[i]);
            return out;
        }
        else if (mode == "rail on") s_railOn = true;
        else if (mode == "rail off") s_railOn = false;
        else if (mode == "jump on")
        {
            s_jumpOn = true;
            if (s_patched && *(const u32 *)JumpRoot == JumpRootWord)
                Process::Patch(JumpRoot, Branch(JumpRoot, Cave + 56));
        }
        else if (mode == "jump off")
        {   // and put the game's own instructions back (both halves of the fix)
            s_jumpOn = false;
            if (Process::CheckAddress(JumpFrames, MEMPERM_READ) && *(const u32 *)JumpFrames == Branch(JumpFrames, Cave + 48))
                Process::Patch(JumpFrames, JumpWords[1]);
            if (*(const u32 *)JumpRoot == Branch(JumpRoot, Cave + 56))
                Process::Patch(JumpRoot, JumpRootWord);
        }
        else if (mode.compare(0, 6, "limit ") == 0) g_rotFixLimit = (float)std::atof(mode.c_str() + 6);
        else if (mode.compare(0, 5, "mask ") == 0) g_rotFixMask = (u32)std::strtoul(mode.c_str() + 5, nullptr, 16);
        if (s_on) g_fps60Step = StepFor(s_playerSteady ? 1u : s_alternate);
        return Utils::Format("fps60mode: %s steps, short loops %s, rotation fix %s, limit %.2f (%lu wraps held)",
                             s_alternate == 2 ? "half" : s_alternate == 3 ? (g_fps60Step == 2 ? "auto (half now)" : "auto (whole now)") : "alternate", g_shortLoopWhole ? "whole" : "half",
                             g_rotFixOn ? "on" : "off", (double)g_rotFixLimit, g_rotFixHits)
               + Utils::Format(" | whole-step groups %02lX calls %lu %lu %lu %lu %lu %lu %lu", g_altGroups, g_groupCalls[0],
                               g_groupCalls[1], g_groupCalls[2], g_groupCalls[3], g_groupCalls[4], g_groupCalls[5], g_groupCalls[6])
               + Utils::Format(" | curves %s %.1f-%.1f (%lu held)", g_curveFixOn ? "on" : "off", (double)g_curveFixLo, (double)g_curveFixHi, g_curveFixHits)
               + Utils::Format(" mask %03lX | by channel %lu %lu %lu  %lu %lu %lu  %lu %lu %lu  %lu", g_rotFixMask,
                               g_rotFixByChannel[0], g_rotFixByChannel[1], g_rotFixByChannel[2], g_rotFixByChannel[3],
                               g_rotFixByChannel[4], g_rotFixByChannel[5], g_rotFixByChannel[6], g_rotFixByChannel[7],
                               g_rotFixByChannel[8], g_rotFixByChannel[9]);
    }

    std::string Fps60Status(void)
    {
        const u32 gm = Manager();
        float speed = 0.f;
        if (s_table != 0) speed = *(const float *)(s_table + TableFirst);
        return Utils::Format("fps60: %s, patch %s, mode byte %d, req %d, scale %.2f, walk entry %.3f, table %08lX, switches %lu",
                             s_on ? "on" : "off",
                             s_patched ? "in" : s_patchFailed ? "FAILED" : "not installed",
                             gm ? (int)*(const u8 *)(gm + FrameMode) : -1, gm ? (int)*(const u8 *)(gm + ReqFrameMode) : -1,
                             (double)s_scale, (double)speed, s_table, s_switches)
               + Utils::Format(" | rail patched %lu times (%s)", s_railPatches,
                               Process::CheckAddress(RailStep, MEMPERM_READ) && *(const u32 *)RailStep == Branch(RailStep, Cave + 32) ? "in now" : "not in now")
               + Utils::Format(" | jump patched %lu times (%s)", s_jumpPatches,
                               Process::CheckAddress(JumpFrames, MEMPERM_READ) && *(const u32 *)JumpFrames == Branch(JumpFrames, Cave + 48) ? "in now" : "not in now")
               + Utils::Format(" | mismatch: slow %lu frames (longest %lu), fast %lu (longest %lu)", s_slowFrames,
                               s_slowMax, s_fastFrames, s_fastMax);
    }
}
