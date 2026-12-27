/* hashmapa.h - mapa SOCKET -> pokazivac. Kolizije se ulancavaju u listu. */
#ifndef HASHMAPA_H
#define HASHMAPA_H

#include "konfig.h"
#include <winsock2.h>
#include <windows.h>

typedef struct Cvor {            /* cvor u kanti */
    SOCKET        kljuc;
    void         *vrijednost;
    struct Cvor  *sljedeci;
} Cvor;

typedef struct {
    Cvor           **kante;      /* niz glava listi */
    int              velicina;   /* broj kanti */
    int              broj;       /* broj elemenata */
    CRITICAL_SECTION cs;
} HashMapa;

int   hm_init(HashMapa *m, int brojKanti);      /* 0 ili -1 */
void  hm_unisti(HashMapa *m);                   /* oslobadja cvorove, ne i vrijednosti */

/* Ove funkcije same zakljucavaju m->cs. Vraceni pokazivac cuva pozivalac. */
int   hm_put(HashMapa *m, SOCKET kljuc, void *vrijednost);  /* 0 ili -1; postojeci kljuc se mijenja */
void *hm_get(HashMapa *m, SOCKET kljuc);                    /* NULL ako ga nema */
void *hm_remove(HashMapa *m, SOCKET kljuc);                 /* uklonjena vrijednost ili NULL */
int   hm_kopirajKljuceve(HashMapa *m, SOCKET *out, int max);/* broj kopiranih */

/* Isto, ali pozivalac vec drzi m->cs. */
int   hm_put_unlocked(HashMapa *m, SOCKET kljuc, void *vrijednost);
void *hm_get_unlocked(HashMapa *m, SOCKET kljuc);
void *hm_remove_unlocked(HashMapa *m, SOCKET kljuc);

#endif
