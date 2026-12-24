// The game's recompiled code as a library of its own (gioco.dll, gioco.so, ...), made on the player's device from their
// dump and loaded by a program that holds no game: runtime/gioco.cpp loads it, planetport/prepara/ makes it.
//
// The library links against nothing, not even the C library: the program hands it a table with all it needs. So it
// can be built with a bare compiler, does not depend on the program's file name (as importing from an .exe would) and
// is the same on every system. It exports `gioco_collega`, which must be called first, and the tables a multi-game
// app's modules have (guest_entries, guest_entry_count and, when the game has them, guest_cros and guest_classes).
#pragma once
#include <stddef.h>
#include <stdint.h>

// Changes whenever RtOspite, CPU or a table's layout does: a library made for another one is refused
#define RT_MODULO_VERSIONE 1u

typedef struct {
    uint32_t versione, dimensione;
    uint8_t *mem;
    GuestIC **ic;
    uint32_t *dispatch_gen;
    volatile uint32_t *preempt_flag;
    void (*dispatch)(CPU *, uint32_t);
    void (*dispatch_ic)(CPU *, uint32_t);
    void (*svc)(CPU *, uint32_t);
    void (*preempt)(CPU *);
    void (*undefined)(CPU *, uint32_t, uint32_t);
    void *(*copia)(void *, const void *, size_t);
    void *(*riempi)(void *, int, size_t);
    double (*rint_)(double), (*ceil_)(double), (*floor_)(double), (*trunc_)(double), (*sqrt_)(double);
    float (*sqrtf_)(float);
} RtOspite;

typedef int (*GiocoCollega)(const RtOspite *);  // 1: ready; 0: made for another version of the program

#ifdef RECOMP_MODULO
#ifdef _WIN32
#define RT_ESPORTA __declspec(dllexport)
#define RT_INTERNO
#else
#define RT_ESPORTA __attribute__((visibility("default")))
#define RT_INTERNO __attribute__((visibility("hidden")))
#endif
extern RT_INTERNO RtOspite rt_ospite;
extern RT_INTERNO uint8_t *g_mem;
#define rt_ic (*rt_ospite.ic)
#define rt_dispatch_gen (*rt_ospite.dispatch_gen)
#define rt_preempt_flag (*rt_ospite.preempt_flag)
static inline void rt_dispatch(CPU *c, uint32_t u) { rt_ospite.dispatch(c, u); }
static inline void rt_dispatch_ic(CPU *c, uint32_t u) { rt_ospite.dispatch_ic(c, u); }
static inline void rt_svc(CPU *c, uint32_t imm) { rt_ospite.svc(c, imm); }
static inline void rt_preempt(CPU *c) { rt_ospite.preempt(c); }
static inline void rt_undefined(CPU *c, uint32_t addr, uint32_t word) { rt_ospite.undefined(c, addr, word); }
#endif
