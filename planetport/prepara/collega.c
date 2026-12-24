// La parte fissa della libreria con il gioco (engine/runtime/modulo.h): riceve dal programma tutto ciò che serve.
// Si compila con -fno-builtin, altrimenti le funzioni qui sotto chiamerebbero sé stesse.
#include "cpu.h"

#ifdef _WIN32
int DllMainCRTStartup(void *dll, unsigned motivo, void *riservato) {
    (void)dll, (void)motivo, (void)riservato;
    return 1;
}
int _fltused = 0;
#endif

RtOspite rt_ospite;
u8 *g_mem;

RT_ESPORTA int gioco_collega(const RtOspite *o) {
    if (o->versione != RT_MODULO_VERSIONE || o->dimensione != sizeof *o) return 0;
    // (campo per campo: copiare tutta la struttura potrebbe diventare una chiamata a memcpy, che ancora non c'è)
    const volatile char *da = (const volatile char *)o;
    volatile char *a = (volatile char *)&rt_ospite;
    for (size_t i = 0; i < sizeof *o; i++) a[i] = da[i];
    g_mem = rt_ospite.mem;
    return 1;
}

RT_INTERNO void *memcpy(void *a, const void *da, size_t n) { return rt_ospite.copia(a, da, n); }
RT_INTERNO void *memset(void *a, int v, size_t n) { return rt_ospite.riempi(a, v, n); }
RT_INTERNO double rint(double x) { return rt_ospite.rint_(x); }
RT_INTERNO double ceil(double x) { return rt_ospite.ceil_(x); }
RT_INTERNO double floor(double x) { return rt_ospite.floor_(x); }
RT_INTERNO double trunc(double x) { return rt_ospite.trunc_(x); }
RT_INTERNO double sqrt(double x) { return rt_ospite.sqrt_(x); }
RT_INTERNO float sqrtf(float x) { return rt_ospite.sqrtf_(x); }
