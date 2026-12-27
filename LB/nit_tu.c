/* nit_tu.c - TU prima konekcije i zahtjeve korisnika i upisuje ih u red Q. */
#include "lb.h"
#include <stdio.h>
#include <stdlib.h>

static void prihvatiKorisnika(void)
{
    KontekstKorisnika *ctx;
    SOCKET s = prihvatiVezu(gListenUR);

    if (s == INVALID_SOCKET)
        return;
    ctx = (KontekstKorisnika *)calloc(1, sizeof(KontekstKorisnika));
    if (ctx == NULL) {
        printf("[TU] GRESKA: nema memorije, korisnik odbijen\n");
        closesocket(s);
        return;
    }
    ctx->sock = s;
    ctx->brojZahtjeva = 1;              /* referenca same konekcije */
    InitializeCriticalSection(&ctx->cs);

    /* Bez rokova bi jedan korisnik koji posalje pola poruke ili ne cita odgovore
       zauvijek blokirao TU, odnosno TA. */
    if (postaviTimeout(s, SO_RCVTIMEO, PRIJEM_TIMEOUT_MS) != 0 ||
        postaviTimeout(s, SO_SNDTIMEO, SLANJE_TIMEOUT_MS) != 0 ||
        hm_put(&korisnici, s, ctx) != 0) {
        printf("[TU] GRESKA: korisnik odbijen\n");
        oslobodiRef(ctx);
        return;
    }
    printf("[TU] korisnik povezan (soket %d)\n", (int)s);
}

static void odjaviKorisnika(KontekstKorisnika *ctx, const char *razlog)
{
    printf("[TU] korisnik odjavljen (soket %d): %s\n", (int)ctx->sock, razlog);
    hm_remove(&korisnici, ctx->sock);
    oslobodiRef(ctx);                   /* soket se zatvara kad zavrse i njegovi zahtjevi */
}

static void primiZahtjev(SOCKET s)
{
    static volatile LONG sljedeciId = 0;
    Zahtjev z;
    KontekstKorisnika *ctx = (KontekstKorisnika *)hm_get(&korisnici, s);

    if (ctx == NULL)
        return;
    if (primiZahtjevPoruku(s, &z.sirina, &z.visina) != 0) {
        odjaviKorisnika(ctx, "veza zatvorena");
        return;
    }
    if (!dimenzijeIspravne(z.sirina, z.visina)) {
        odjaviKorisnika(ctx, "neispravne dimenzije");
        return;
    }
    z.kontekst = ctx;
    z.pokusaja = 0;
    z.reqId = (int)InterlockedIncrement(&sljedeciId);

    InterlockedIncrement(&ctx->brojZahtjeva);
    InterlockedIncrement(&gPrimljeno);
    if (kb_push(&Q, &z) != 0) {         /* ceka dok je Q pun; -1 samo pri gasenju LB-a */
        InterlockedDecrement(&gPrimljeno);
        oslobodiRef(ctx);
    }
}

DWORD WINAPI nitTU(LPVOID param)
{
    SOCKET snimak[FD_SETSIZE];
    (void)param;

    while (!gKrajPrijema) {
        struct timeval tv = { 0, SELECT_TIMEOUT_MS * 1000 };
        fd_set rs;
        int i, r;
        int n = hm_kopirajKljuceve(&korisnici, snimak, FD_SETSIZE - 1);

        FD_ZERO(&rs);
        for (i = 0; i < n; i++)
            FD_SET(snimak[i], &rs);
        if (n < FD_SETSIZE - 1)         /* inace novi korisnici cekaju u listen redu */
            FD_SET(gListenUR, &rs);

        r = select(0, &rs, NULL, NULL, &tv);
        if (r == SOCKET_ERROR) {
            printf("[TU] GRESKA: select %d\n", WSAGetLastError());
            Sleep(SELECT_TIMEOUT_MS);
            continue;
        }
        if (r == 0)
            continue;
        if (FD_ISSET(gListenUR, &rs))
            prihvatiKorisnika();
        for (i = 0; i < n && !gKrajPrijema; i++)
            if (FD_ISSET(snimak[i], &rs))
                primiZahtjev(snimak[i]);
    }
    return 0;
}
