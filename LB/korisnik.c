/* korisnik.c - slanje slike korisniku i zivotni vijek njegovog konteksta. */
#include "lb.h"
#include <stdio.h>
#include <stdlib.h>

/* Vraca sliku korisniku koji ju je trazio. */
void posaljiKorisniku(KontekstKorisnika *ctx, int sirina, int visina,
                      const unsigned char *slika)
{
    int greska = 0;

    EnterCriticalSection(&ctx->cs);     /* poruka i slika moraju otici zajedno */
    if (!ctx->prekinut) {
        if (posaljiZahtjevPoruku(ctx->sock, sirina, visina) != 0 ||
            sendAll(ctx->sock, (const char *)slika, sirina * visina) != 0) {
            /* Tok je mozda prekinut usred slike, pa se ovom korisniku vise ne salje.
               shutdown budi TU, koja ga zatim odjavljuje. */
            ctx->prekinut = 1;
            shutdown(ctx->sock, SD_BOTH);
            greska = 1;
        }
    }
    LeaveCriticalSection(&ctx->cs);
    if (greska)
        printf("[LB] slanje korisniku nije uspjelo (soket %d)\n", (int)ctx->sock);
}

/* Zatvara vezu korisniku ciji se zahtjev ne moze ispuniti, da ne ceka zauvijek. */
void prekiniKorisnika(KontekstKorisnika *ctx)
{
    EnterCriticalSection(&ctx->cs);
    ctx->prekinut = 1;
    shutdown(ctx->sock, SD_BOTH);
    LeaveCriticalSection(&ctx->cs);
}

void oslobodiRef(KontekstKorisnika *ctx)
{
    if (InterlockedDecrement(&ctx->brojZahtjeva) == 0) {
        closesocket(ctx->sock);
        DeleteCriticalSection(&ctx->cs);
        free(ctx);
    }
}
