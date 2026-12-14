#ifndef POMO_H
#define POMO_H

/* Pomodoro timer. Hardware independent: the current time is passed in. */
#include <stdint.h>
#include <stdbool.h>

typedef enum { P_IDLE, P_WORK, P_BREAK, P_LONG_BREAK } PomoPhase;
typedef enum { PE_NONE, PE_WORK_DONE, PE_BREAK_DONE } PomoEvent;

typedef struct {
    uint32_t workS, breakS, longS;   /* seconds */
    uint8_t  longEvery;              /* long break after every n focus sessions */
} PomoDurations;

void      Pomo_Init(uint32_t now);
PomoEvent Pomo_Tick(uint32_t now);              /* call every loop */

void Pomo_Start(const PomoDurations *d);        /* start a new focus session */
void Pomo_SetPaused(bool p);
void Pomo_Reset(void);                          /* back to IDLE, counter cleared */
void Pomo_Skip(void);                           /* finish current phase now */

PomoPhase Pomo_Phase(void);
bool      Pomo_Paused(void);
bool      Pomo_Running(void);                   /* not IDLE and not paused */
uint32_t  Pomo_RemainingMs(void);
uint32_t  Pomo_TotalMs(void);
uint8_t   Pomo_Cycles(void);                    /* focus sessions finished in this round */
const PomoDurations *Pomo_Durations(void);

#endif
