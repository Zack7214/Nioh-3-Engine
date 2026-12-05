// Extra weapon slots: pure logic (src/extra_weapons.h). No game.
#include <stdio.h>
#include "../src/extra_weapons.h"
static int g_fail, g_n;
static void expect(int cond, const char* msg) {
    ++g_n;
    if (cond) return;
    fprintf(stderr, "FAIL %s\n", msg);
    g_fail = 1;
}
static EwState St(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t n0, uint32_t n1, int active) {
    EwState s;
    for (int p = 0; p < EW_MAXPOS; ++p) s.ring[p] = EW_NONE;
    s.ring[0] = r0; s.ring[1] = r1; s.ring[2] = r2; s.ring[3] = r3;
    s.nat[0] = n0; s.nat[1] = n1; s.active = active; s.loaded[0] = s.loaded[1] = -1;
    EwSync(&s);
    return s;
}
#define N EW_NONE
int main(void) {
    // ---- key text
    EwKey k = {0x1A2B, 0x0123456789ABCDEFull, 57}, k2; char t[64];
    EwKeyFormat(&k, t, sizeof t);
    expect(!strcmp(t, "1A2B,123456789ABCDEF,57"), "key format");
    expect(EwKeyParse(t, &k2) && k2.id == k.id && k2.serial == k.serial && k2.idx == k.idx, "key round trip");
    expect(!EwKeyParse("", &k2) && EwKeyEmpty(&k2), "empty text = empty key");
    expect(!EwKeyParse("zz", &k2) && !EwKeyParse("0,1,2", &k2) && !EwKeyParse("FFFF,1,2", &k2), "malformed / id 0 / id FFFF refused");
    EwKey e = {0, 0, 0}; EwKeyFormat(&e, t, sizeof t); expect(t[0] == 0, "empty key formats to nothing");

    // ---- resolve
    uint16_t ids[6] = {10, 20, 20, 30, 40, 20};
    uint64_t ser[6] = {1, 2, 3, 4, 5, 0};
    int weak = 0;
    EwKey a = {20, 3, 2};
    expect(EwResolve(&a, ids, ser, 6, &weak) == 2 && !weak, "exact index");
    a.idx = 4; expect(EwResolve(&a, ids, ser, 6, &weak) == 2 && !weak, "moved record found by (id, serial)");
    a.serial = 99; a.idx = 1; expect(EwResolve(&a, ids, ser, 6, &weak) == 1 && weak, "serial changed: same index and id still match (weak)");
    a.idx = 0; expect(EwResolve(&a, ids, ser, 6, &weak) == EW_NONE, "3 records with id 20, none at the index: ambiguous = not resolved");
    EwKey b = {30, 77, 0}; expect(EwResolve(&b, ids, ser, 6, &weak) == 3 && weak, "unique id fallback");
    EwKey c = {50, 1, 0}; expect(EwResolve(&c, ids, ser, 6, &weak) == EW_NONE, "not owned");
    expect(EwResolve(&e, ids, ser, 6, &weak) == EW_NONE, "empty key");
    EwKey d = {40, 5, 9999}; expect(EwResolve(&d, ids, ser, 6, &weak) == 4, "index past the bag end");

    // ---- the game's own switch: ON never equips by itself (only captures game-menu changes)
    EwState s = St(100, 101, 102, N, 100, 101, 1);
    EwPlan p = EwPlanTick(&s, 1, 0);
    expect(p.op == EW_OP_NONE, "ON, after a game switch: nothing is changed");
    s = St(100, 101, 102, 103, 102, 101, 0);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "ON, extra in hand: nothing is changed");

    // ---- combo
    expect(EwComboPressed(EW_PAD_R1, EW_PAD_R1 | EW_PAD_RIGHT), "R1 held, right pressed");
    expect(!EwComboPressed(EW_PAD_R1 | EW_PAD_RIGHT, EW_PAD_R1 | EW_PAD_RIGHT), "held: once");
    expect(!EwComboPressed(0, EW_PAD_RIGHT), "right alone: nothing");
    expect(!EwComboPressed(0, EW_PAD_R1), "R1 alone: nothing");
    expect(EwComboPressed(0, EW_PAD_R1 | EW_PAD_RIGHT), "both in the same poll");
    expect(!EwComboPressed(EW_PAD_RIGHT, EW_PAD_R1 | EW_PAD_RIGHT), "right first, then R1: nothing");

    // ---- press: ring A=100 B=101 C=102 D=103; the next weapon goes into the put-away slot, then the game's switch draws it
    s = St(100, 101, 102, N, 100, 101, 0);  // A in hand (slot 0), B in slot 1: B is next and already there: switch only
    p = EwPressNext(&s); expect(p.op == EW_OP_SWITCH && p.slot == 1 && p.idx == 101 && p.pos == 1, "A in hand, B ready: just the game's switch");
    s = St(100, 101, 102, N, 100, 101, 1);  // B in hand (slot 1), A in slot 0: C into slot 0
    p = EwPressNext(&s); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 102 && p.pos == 2, "B in hand: C into the put-away slot");
    s = St(100, 101, 102, N, 102, 101, 0);  // C in hand: wraps to A, into slot 1
    p = EwPressNext(&s); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 100, "C in hand: wraps to A");
    s = St(100, 101, 102, 103, 102, 101, 0);
    p = EwPressNext(&s); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 103, "C in hand with D: D next");
    s = St(100, 101, N, N, 100, 101, 0);
    p = EwPressNext(&s); expect(p.op == EW_OP_SWITCH && p.idx == 101, "only two weapons: same as the game's switch");
    s = St(100, N, N, N, 100, 101, 0); s.ring[1] = N;
    p = EwPressNext(&s); expect(p.op == EW_OP_NONE, "one weapon only: nothing");
    s = St(100, 101, 102, N, 300, 101, 0); s.loaded[0] = -1;  // held weapon not in the list: from weapon 1
    p = EwPressNext(&s); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 100, "held weapon not in the list: from weapon 1");
    s.active = 7; p = EwPressNext(&s); expect(p.op == EW_OP_NONE, "unknown hands slot: nothing");

    // ---- capture: new ring
    s = St(N, N, N, N, 100, 101, 0);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.slot == 0 && p.pos == 0 && p.idx == 100, "new ring: slot 0 -> position 1");
    s.ring[0] = 100; EwSync(&s);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.slot == 1 && p.pos == 1 && p.idx == 101, "then slot 1 -> position 2");
    s.ring[1] = 101; EwSync(&s);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "then nothing");
    // game menu changes the weapon of the slot that holds extra C (position 3): X replaces C, not A or B
    s = St(100, 101, 102, N, 100, 102, 0);  // A in hand, C loaded in slot 1 (loaded[1] = 2)
    s.nat[1] = 200;                          // the player picked X in the game's menu for slot 1
    EwSync(&s);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.slot == 1 && p.pos == 2 && p.idx == 200, "game menu edit replaces the position loaded there");
    // unknown history, position j holds the weapon of the other slot: first empty extra position
    s = St(101, 100, N, N, 300, 101, 0);  // slot 1 holds ring[0]; slot 0 foreign, loaded unknown -> position 0 is in use by slot 1
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.pos == 2 && p.idx == 300, "busy position: first empty extra");
    s = St(101, 100, 102, 103, 300, 101, 0); s.ring[4] = 104; s.ring[5] = 105;
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "ring full and position busy: no capture");
    s = St(N, N, N, N, 100, 101, 0);
    p = EwPlanTick(&s, 0, 0); expect(p.op == EW_OP_NONE, "feature OFF and no restore: nothing at all");
    s = St(500, N, N, N, 100, 101, 0);  // weapon 1 picked in the mod menu (500, not in a game slot), then ON: slot 0's weapon goes to position 3
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.slot == 0 && p.pos == 2 && p.idx == 100, "a mod menu pick is never overwritten");

    // ---- mod menu re-pick of the held weapon's position (detached slot): no capture back; the next press goes on from that position
    s = St(100, 101, 102, N, 102, 101, 0);  // holding C (position 3) in slot 0
    s.ring[2] = 103; s.loaded[0] = -2 - 2;   // the menu set position 3 = D while C is in hand
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "re-picked held position: no capture of C");
    p = EwPressNext(&s); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 100, "press after a re-pick: next after position 3 is A");
    s.nat[0] = 103; EwSync(&s);
    expect(s.loaded[0] == 2, "detached slot attaches again once it holds a ring weapon");

    // ---- restore (OFF): straight back, the put-away slot first, then the slot in your hands
    s = St(100, 101, 102, N, 102, 101, 0);  // holding C, B in slot 1: A replaces C in your hands
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 100 && p.pos == 0, "restore: A into your hands (B already in the other slot)");
    s = St(100, 101, 102, N, 102, 103, 0);  // holding C, D in slot 1: A into the put-away slot 1 first
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 100, "restore: put-away slot first");
    s = St(100, 101, 102, N, 102, 100, 0);  // then B replaces C in your hands
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 101, "restore: then the slot in your hands");
    s = St(100, 101, 102, N, 101, 100, 1);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_RESTORED, "restore complete (either order)");
    s = St(100, N, 102, N, 102, 300, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.idx == 100 && p.slot == 1, "restore with one home weapon");
    s = St(N, N, 102, N, 102, 300, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_RESTORED, "nothing to restore");
    s = St(100, 101, 102, N, 102, 101, 0);
    p = EwPlanTick(&s, 1, 1); expect(p.op == EW_OP_NONE, "ON wins over a stale restore flag (no automatic equip)");

    // ---- picker
    uint32_t own[5] = {100, 101, 102, 103, 104}, ring[EW_MAXPOS] = {100, 101, 102, N, N, N};
    uint32_t q = EwPickStep(EW_NONE, 1, own, 5, ring, 3);
    expect(q == 103, "picker skips weapons already in the ring");
    q = EwPickStep(q, 1, own, 5, ring, 3); expect(q == 104, "next");
    q = EwPickStep(q, 1, own, 5, ring, 3); expect(q == EW_NONE, "wraps to (empty)");
    q = EwPickStep(EW_NONE, -1, own, 5, ring, 3); expect(q == 104, "left from (empty) = last");
    q = EwPickStep(EW_NONE, 1, own, 5, ring, 2); expect(q == 102, "the edited position's own weapon is a choice");
    uint32_t ring2[EW_MAXPOS] = {100, 101, 102, 103, 104, N};
    q = EwPickStep(EW_NONE, 1, own, 5, ring2, 5); expect(q == EW_NONE, "nothing left to pick");

    if (!g_fail) printf("extra_weapons_test: %d checks OK\n", g_n);
    return g_fail;
}
