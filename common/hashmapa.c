/* hashmapa.c - hash mapa sa ulancavanjem i jednom kriticnom sekcijom. */
#include "hashmapa.h"
#include <stdlib.h>

static int hash(const HashMapa *m, SOCKET kljuc)
{
    return (int)((unsigned)kljuc % (unsigned)m->velicina);
}

int hm_init(HashMapa *m, int brojKanti)
{
    m->kante = (Cvor **)calloc((size_t)brojKanti, sizeof(Cvor *));
    if (m->kante == NULL)
        return -1;
    m->velicina = brojKanti;
    m->broj = 0;
    InitializeCriticalSection(&m->cs);
    return 0;
}

void hm_unisti(HashMapa *m)
{
    int i;
    for (i = 0; i < m->velicina; i++) {
        Cvor *c = m->kante[i];
        while (c != NULL) {
            Cvor *sljedeci = c->sljedeci;
            free(c);
            c = sljedeci;
        }
    }
    free(m->kante);
    m->kante = NULL;
    m->velicina = 0;
    m->broj = 0;
    DeleteCriticalSection(&m->cs);
}

int hm_put_unlocked(HashMapa *m, SOCKET kljuc, void *vrijednost)
{
    int   i = hash(m, kljuc);
    Cvor *c;

    for (c = m->kante[i]; c != NULL; c = c->sljedeci) {
        if (c->kljuc == kljuc) {
            c->vrijednost = vrijednost;
            return 0;
        }
    }
    c = (Cvor *)malloc(sizeof(Cvor));
    if (c == NULL)
        return -1;
    c->kljuc = kljuc;
    c->vrijednost = vrijednost;
    c->sljedeci = m->kante[i];      /* dodavanje na pocetak liste, O(1) */
    m->kante[i] = c;
    m->broj++;
    return 0;
}

void *hm_get_unlocked(HashMapa *m, SOCKET kljuc)
{
    Cvor *c;
    for (c = m->kante[hash(m, kljuc)]; c != NULL; c = c->sljedeci) {
        if (c->kljuc == kljuc)
            return c->vrijednost;
    }
    return NULL;
}

void *hm_remove_unlocked(HashMapa *m, SOCKET kljuc)
{
    Cvor **veza = &m->kante[hash(m, kljuc)];

    while (*veza != NULL) {
        Cvor *c = *veza;
        if (c->kljuc == kljuc) {
            void *vrijednost = c->vrijednost;
            *veza = c->sljedeci;    /* prevezi, pa oslobodi */
            free(c);
            m->broj--;
            return vrijednost;
        }
        veza = &c->sljedeci;
    }
    return NULL;
}

int hm_put(HashMapa *m, SOCKET kljuc, void *vrijednost)
{
    int r;
    EnterCriticalSection(&m->cs);
    r = hm_put_unlocked(m, kljuc, vrijednost);
    LeaveCriticalSection(&m->cs);
    return r;
}

void *hm_get(HashMapa *m, SOCKET kljuc)
{
    void *v;
    EnterCriticalSection(&m->cs);
    v = hm_get_unlocked(m, kljuc);
    LeaveCriticalSection(&m->cs);
    return v;
}

void *hm_remove(HashMapa *m, SOCKET kljuc)
{
    void *v;
    EnterCriticalSection(&m->cs);
    v = hm_remove_unlocked(m, kljuc);
    LeaveCriticalSection(&m->cs);
    return v;
}

int hm_kopirajKljuceve(HashMapa *m, SOCKET *out, int max)
{
    int i, n = 0;
    EnterCriticalSection(&m->cs);
    for (i = 0; i < m->velicina && n < max; i++) {
        Cvor *c;
        for (c = m->kante[i]; c != NULL && n < max; c = c->sljedeci)
            out[n++] = c->kljuc;
    }
    LeaveCriticalSection(&m->cs);
    return n;
}
