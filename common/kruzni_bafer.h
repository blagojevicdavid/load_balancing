/* kruzni_bafer.h - red Q: kruzni bafer sa dva semafora i kriticnom sekcijom.
   semMjesta broji slobodna mjesta, semPodaci broji zahtjeve, cs stiti head/tail/count. */
#ifndef KRUZNI_BAFER_H
#define KRUZNI_BAFER_H

#include "konfig.h"
#include <winsock2.h>
#include <windows.h>

struct KontekstKorisnika;        /* definisan u LB/lb.h, bafer ga samo prenosi */

typedef struct {                 /* element reda Q */
    struct KontekstKorisnika *kontekst;  /* kome se vraca slika */
    int                       reqId;
    int                       sirina;
    int                       visina;
    int                       pokusaja;  /* koliko je radnika palo radeci ga */
} Zahtjev;

typedef struct {
    Zahtjev         *niz;        /* velicina elemenata */
    int              kapacitet;  /* PV: koliko najvise upisuje kb_push */
    int              velicina;   /* PV + rezerva za vracene zahtjeve */
    int              vraceni;    /* koliko je vracenih na pocetku reda (kb_vrati) */
    int              head;       /* odakle se cita */
    int              tail;       /* gdje ide sljedeci upis */
    int              count;
    volatile LONG    zatvoren;   /* 1 = servis se gasi, kb_push vise ne upisuje */
    CRITICAL_SECTION cs;
    HANDLE           semMjesta;  /* init PV, max PV */
    HANDLE           semPodaci;  /* init 0,  max PV + rezerva */
} KruzniBafer;

int  kb_init(KruzniBafer *q, int kapacitet, int rezerva);   /* 0 ili -1 */
void kb_unisti(KruzniBafer *q);

int  kb_push(KruzniBafer *q, const Zahtjev *z);     /* ceka mjesto; -1 ako je bafer zatvoren */
void kb_pop(KruzniBafer *q, Zahtjev *z);            /* ceka podatak */
void kb_uzmi(KruzniBafer *q, Zahtjev *z);           /* semPodaci je vec uzet */
void kb_vrati(KruzniBafer *q, const Zahtjev *z);    /* na pocetak reda, nikad ne ceka */
int  kb_count(KruzniBafer *q);
void kb_zatvori(KruzniBafer *q);                    /* budi niti koje cekaju u kb_push */

#endif
