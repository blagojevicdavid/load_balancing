/* nit_h.c - thread pool: jedna nit H po radniku. Uzima zahtjev iz Q i salje JOB.
   Rezultat (DONE) prima TA i predaje ga ovoj niti, koja sliku salje korisniku. Spor
   korisnik tako zadrzava samo ovog radnika, a ne i ostale. */
#include "lb.h"
#include <stdio.h>
#include <stdlib.h>

/* Isporucuje sliku koju je predala TA, ako je ima, i oslobadja radnika. */
static void isporuci(Radnik *r)
{
    unsigned char *slika;

    EnterCriticalSection(&evidencijaWR.cs);
    slika = r->slika;
    LeaveCriticalSection(&evidencijaWR.cs);
    if (slika == NULL)
        return;

    if (!gNeSalji)
        posaljiKorisniku(r->posao.kontekst, r->posao.sirina, r->posao.visina, slika);
    free(slika);
    oslobodiRef(r->posao.kontekst);

    EnterCriticalSection(&evidencijaWR.cs);
    r->slika = NULL;
    r->trenutni = NULL;
    r->obradio++;
    if (r->stanje == WR_ZAUZET)
        r->stanje = WR_SLOBODAN;
    LeaveCriticalSection(&evidencijaWR.cs);
    InterlockedIncrement(&gObradjeno);
}

DWORD WINAPI nitH(LPVOID param)
{
    Radnik *r = (Radnik *)param;

    for (;;) {
        HANDLE h[2];
        DWORD  w;
        int    gasiSe;

        WaitForSingleObject(r->semSlobodan, INFINITE);      /* posao je gotov (ili gasenje) */
        isporuci(r);

        /* Drugi zeton u semSlobodan znaci gasenje. Indeks 0 ima prednost kad su
           spremna oba, pa radnik koji se gasi ne uzima novi posao. */
        h[0] = r->semSlobodan;
        h[1] = Q.semPodaci;
        w = WaitForMultipleObjects(2, h, FALSE, INFINITE);
        if (w != WAIT_OBJECT_0 + 1) {
            if (w != WAIT_OBJECT_0)
                printf("[H%d] GRESKA: cekanje %lu\n", r->id, GetLastError());
            break;
        }

        /* Trka sa TM: ko prvi promijeni stanje pod kriticnom sekcijom, taj pobjedjuje. */
        EnterCriticalSection(&evidencijaWR.cs);
        gasiSe = r->stanje == WR_GASI_SE;
        if (!gasiSe)
            r->stanje = WR_ZAUZET;
        LeaveCriticalSection(&evidencijaWR.cs);
        if (gasiSe) {
            ReleaseSemaphore(Q.semPodaci, 1, NULL);         /* zahtjev ostaje u Q za drugog */
            break;
        }

        kb_uzmi(&Q, &r->posao);
        EnterCriticalSection(&evidencijaWR.cs);
        r->trenutni = &r->posao;
        LeaveCriticalSection(&evidencijaWR.cs);

        /* Ako slanje ne uspije, veza je pala: TA to vidi i pusta zetone za izlaz. */
        if (posaljiRadnikPoruku(r->sock, MSG_JOB, r->posao.reqId,
                                r->posao.sirina, r->posao.visina) != 0)
            printf("[H%d] GRESKA: slanje JOB %d\n", r->id, WSAGetLastError());
    }

    /* SHUTDOWN salje H, jer soket i Radnik sigurno postoje dok ova nit ne zavrsi. */
    posaljiRadnikPoruku(r->sock, MSG_SHUTDOWN, 0, 0, 0);
    return 0;
}
