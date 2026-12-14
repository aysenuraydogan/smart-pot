#include "pomo.h"

static PomoPhase phase = P_IDLE;
static bool paused = false;
static uint32_t remainingMs = 0, totalMs = 0, lastTick = 0;
static uint8_t cycles = 0;
static PomoDurations dur = { 25 * 60, 5 * 60, 15 * 60, 4 };
static PomoEvent pending = PE_NONE;

static void enter(PomoPhase p)
{
    phase = p;
    paused = false;
    switch (p) {
    case P_WORK:       totalMs = dur.workS  * 1000u; break;
    case P_BREAK:      totalMs = dur.breakS * 1000u; break;
    case P_LONG_BREAK: totalMs = dur.longS  * 1000u; break;
    default:           totalMs = 0; break;
    }
    remainingMs = totalMs;
}

static void finishPhase(void)
{
    if (phase == P_WORK) {
        cycles++;
        pending = PE_WORK_DONE;
        if (dur.longEvery && cycles >= dur.longEvery) { cycles = 0; enter(P_LONG_BREAK); }
        else enter(P_BREAK);
    } else if (phase == P_BREAK || phase == P_LONG_BREAK) {
        pending = PE_BREAK_DONE;
        enter(P_IDLE);
    }
}

void Pomo_Init(uint32_t now) { lastTick = now; enter(P_IDLE); cycles = 0; }

PomoEvent Pomo_Tick(uint32_t now)
{
    uint32_t dt = now - lastTick;
    lastTick = now;
    if (phase != P_IDLE && !paused) {
        if (dt >= remainingMs) { remainingMs = 0; finishPhase(); }
        else remainingMs -= dt;
    }
    PomoEvent e = pending;
    pending = PE_NONE;
    return e;
}

void Pomo_Start(const PomoDurations *d)
{
    if (d) dur = *d;
    enter(P_WORK);
}

void Pomo_SetPaused(bool p) { if (phase != P_IDLE) paused = p; }
void Pomo_Reset(void)       { enter(P_IDLE); cycles = 0; }
void Pomo_Skip(void)        { if (phase != P_IDLE) { remainingMs = 0; finishPhase(); } }

PomoPhase Pomo_Phase(void)       { return phase; }
bool      Pomo_Paused(void)      { return paused; }
bool      Pomo_Running(void)     { return phase != P_IDLE && !paused; }
uint32_t  Pomo_RemainingMs(void) { return remainingMs; }
uint32_t  Pomo_TotalMs(void)     { return totalMs; }
uint8_t   Pomo_Cycles(void)      { return cycles; }
const PomoDurations *Pomo_Durations(void) { return &dur; }
