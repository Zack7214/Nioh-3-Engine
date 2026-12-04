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

    // ---- cycle: ring A=100 B=101 C=102 D=103
    EwState s = St(100, 101, 102, N, 100, 101, 0);  // holding A in slot 0, B in slot 1: next after A is B, already loaded
    EwPlan p = EwPlanTick(&s, 1, 0);
    expect(p.op == EW_OP_NONE, "A in hand, B ready: nothing to do");
    s = St(100, 101, 102, N, 100, 101, 1);  // switched to B (slot 1): slot 0 gets C
    p = EwPlanTick(&s, 1, 0);
    expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 102 && p.pos == 2, "B in hand: C goes into the put-away slot 0");
    s = St(100, 101, 102, N, 102, 101, 0);  // switched to C (slot 0): slot 1 gets A (wrap)
    p = EwPlanTick(&s, 1, 0);
    expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 100 && p.pos == 0, "C in hand: wraps to A in slot 1");
    s = St(100, 101, 102, 103, 102, 101, 0);
    p = EwPlanTick(&s, 1, 0);
    expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 103, "C in hand with D in the ring: D next");
    s = St(100, N, 102, N, 100, 102, 0);  // a gap in the ring is skipped
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "gap: A then C, C already loaded");
    s = St(100, N, 102, N, 102, 100, 0);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "two weapons only: nothing to cycle");
    s = St(100, 101, 102, N, 101, 100, 1);  // holding A in slot 1: B next, slot 0 has B already
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "order follows the ring, not the slot numbers");
    s = St(100, 101, 102, N, 100, 101, 0); s.active = 7;
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "unknown active slot: nothing");
    s = St(100, 101, 102, N, 100, N, 0);  // the other game slot is empty: it gets the next ring weapon
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 101, "empty put-away slot is filled");
    s = St(100, 101, 102, N, N, 101, 0);  // empty hands slot: nothing (the held weapon is not in the ring)
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "nothing held: no equip");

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
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "ring full and position busy: no capture, no cycle (held weapon not in ring)");
    s = St(N, N, N, N, 100, 101, 0);
    p = EwPlanTick(&s, 0, 0); expect(p.op == EW_OP_NONE, "feature OFF and no restore: nothing at all");
    s = St(500, N, N, N, 100, 101, 0);  // weapon 1 picked in the mod menu (500, not in a game slot), then ON: slot 0's weapon goes to position 3
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.slot == 0 && p.pos == 2 && p.idx == 100, "a mod menu pick is never overwritten");

    // ---- mod menu re-pick of the held weapon's position (detached slot): no capture back, the cycle goes on from that position
    s = St(100, 101, 102, N, 102, 101, 0);  // holding C (position 3) in slot 0
    s.ring[2] = 103; s.loaded[0] = -2 - 2;   // the menu set position 3 = D while C is in hand
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 100, "re-picked held position: no capture of C, next after position 3 is A");
    s = St(100, 101, 102, N, 102, 100, 0); s.ring[2] = 103; s.loaded[0] = -2 - 2;
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "A already ready: nothing");
    s.nat[0] = 103; EwSync(&s);
    expect(s.loaded[0] == 2, "detached slot attaches again once it holds a ring weapon");

    // ---- restore
    s = St(100, 101, 102, N, 102, 101, 0);  // OFF while holding C, B ready in slot 1: wait for the switch (B is not replaced)
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_NONE, "restore: a home weapon is ready, wait");
    s = St(100, 101, 102, N, 102, 101, 1);  // switched to B: A into slot 0 (C put away)
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 100 && p.pos == 0, "restore: A into the put-away slot");
    s = St(100, 101, 102, N, 102, 103, 0);  // holding C, D in slot 1: A into slot 1
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 100, "restore: extra in hand, A into the other slot");
    s = St(100, 101, 102, N, 102, 100, 0);  // after that: holding C, A in slot 1; B missing, waits for the switch
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_NONE, "restore waits for the player's switch");
    s = St(100, 101, 102, N, 102, 100, 1);  // switched: holding A (slot 1), C in slot 0 -> B into slot 0
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 101, "restore: B after the switch");
    s = St(100, 101, 102, N, 101, 100, 1);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_RESTORED, "restore complete (either order)");
    s = St(100, N, 102, N, 102, 300, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.idx == 100 && p.slot == 1, "restore with one home weapon");
    s = St(N, N, 102, N, 102, 300, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_RESTORED, "nothing to restore");
    s = St(100, 101, 102, N, 102, 101, 0);
    p = EwPlanTick(&s, 1, 1); expect(p.op == EW_OP_EQUIP && p.idx == 100 && p.slot == 1, "ON wins over a stale restore flag (cycle: after C comes A)");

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
