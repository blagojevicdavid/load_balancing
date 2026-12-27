/* UR - korisnik. main salje zahtjeve, nit TR prima i provjerava odgovore.
   UR.exe <host> <brojZahtjeva> <sirina> <visina> [--bez-odgovora] [--razmak-ms N]
   Dimenzija 0 znaci slucajnu vrijednost iz [10, 200] za svaki zahtjev. */
#include "../common/mreza.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ZASTOJ_MS 30000      /* bez ijednog novog odgovora ovoliko dugo = zastoj */

typedef struct {             /* parametri niti TR, zive u main-u dok TR ne zavrsi */
    SOCKET         sock;
    int            brojZahtjeva;
    volatile LONG *ocekivano;   /* koliko se odgovora ceka za par (sirina, visina) */
    volatile LONG  primljeno;
    volatile LONG  greske;
} ParametriTR;

static int indeksDim(int sirina, int visina)
{
    return (sirina - 1) * MAX_DIM + (visina - 1);
}

/* 1 ako su svi pikseli boje od 0 do 9. */
static int slikaIspravna(const unsigned char *slika, int n)
{
    int i;
    for (i = 0; i < n; i++)
        if (slika[i] > 9)
            return 0;
    return 1;
}

static DWORD WINAPI nitTR(LPVOID param)
{
    ParametriTR *p = (ParametriTR *)param;
    int sirina, visina;

    while (p->primljeno < p->brojZahtjeva) {
        unsigned char *slika;
        int n;

        if (primiZahtjevPoruku(p->sock, &sirina, &visina) != 0) {
            printf("[UR] veza zatvorena prije svih odgovora\n");
            return 1;
        }
        if (!dimenzijeIspravne(sirina, visina)) {
            /* Ne znamo koliko bajtova slijedi, pa se tok vise ne moze pratiti. */
            printf("[UR] GRESKA: odgovor sa dimenzijama %dx%d\n", sirina, visina);
            InterlockedIncrement(&p->greske);
            return 1;
        }
        n = sirina * visina;
        slika = (unsigned char *)malloc((size_t)n);
        if (slika == NULL) {
            printf("[UR] GRESKA: nema memorije\n");
            return 1;
        }
        if (recvAll(p->sock, (char *)slika, n) != 0) {
            printf("[UR] veza prekinuta usred slike\n");
            free(slika);
            return 1;
        }
        /* Odgovori ne stizu redom: provjerava se da je bas ovaj par dimenzija
           trazen i da jos nije vracen, i da su svi pikseli u opsegu. */
        if (InterlockedDecrement(&p->ocekivano[indeksDim(sirina, visina)]) < 0 ||
            !slikaIspravna(slika, n))
            InterlockedIncrement(&p->greske);
        free(slika);
        InterlockedIncrement(&p->primljeno);
    }
    return 0;
}

static int dimenzija(int zadata)
{
    return zadata != 0 ? zadata : 10 + rand() % 191;
}

/* Salje sve zahtjeve, vraca broj poslatih. */
static int posaljiSve(ParametriTR *p, int sirina, int visina, int razmakMs)
{
    int i;
    for (i = 0; i < p->brojZahtjeva; i++) {
        int w = dimenzija(sirina), h = dimenzija(visina);
        /* Prije slanja, jer odgovor moze stici odmah. */
        if (dimenzijeIspravne(w, h))
            InterlockedIncrement(&p->ocekivano[indeksDim(w, h)]);
        if (posaljiZahtjevPoruku(p->sock, w, h) != 0) {
            printf("[UR] GRESKA: slanje zahtjeva %d (%d)\n", i + 1, WSAGetLastError());
            break;
        }
        if (razmakMs > 0)
            Sleep((DWORD)razmakMs);
    }
    return i;
}

/* Ceka TR. Ako dugo nema novih odgovora, prekida vezu da se TR probudi. */
static void sacekajTR(HANDLE tr, ParametriTR *p)
{
    LONG prije = p->primljeno;
    while (WaitForSingleObject(tr, ZASTOJ_MS) == WAIT_TIMEOUT) {
        if (p->primljeno == prije) {
            printf("[UR] zastoj: %d s bez odgovora, prekidam\n", ZASTOJ_MS / 1000);
            shutdown(p->sock, SD_BOTH);
            WaitForSingleObject(tr, INFINITE);
            return;
        }
        prije = p->primljeno;
    }
}

static int upotreba(void)
{
    printf("Upotreba: UR.exe <host> <brojZahtjeva> <sirina> <visina> "
           "[--bez-odgovora] [--razmak-ms N]\n"
           "  sirina/visina 0 = slucajno iz [10, 200]\n");
    return 1;
}

int main(int argc, char **argv)
{
    ParametriTR p;
    HANDLE tr = NULL;
    int sirina, visina, i, poslato, ok;
    int bezOdgovora = 0, razmakMs = 0;
    ULONGLONG pocetak;
    double trajanje;

    if (argc < 5)
        return upotreba();
    memset(&p, 0, sizeof(p));
    p.brojZahtjeva = atoi(argv[2]);
    sirina = atoi(argv[3]);
    visina = atoi(argv[4]);
    for (i = 5; i < argc; i++) {
        if (strcmp(argv[i], "--bez-odgovora") == 0)
            bezOdgovora = 1;
        else if (strcmp(argv[i], "--razmak-ms") == 0 && i + 1 < argc)
            razmakMs = atoi(argv[++i]);
        else
            return upotreba();
    }
    if (p.brojZahtjeva <= 0 || razmakMs < 0)
        return upotreba();
    if (sirina < 0 || sirina > MAX_DIM || visina < 0 || visina > MAX_DIM)
        printf("[UR] UPOZORENJE: dimenzije van [1, %d], LB ce zatvoriti vezu\n", MAX_DIM);

    srand((unsigned)(GetCurrentProcessId() ^ GetTickCount()));
    p.ocekivano = (volatile LONG *)calloc((size_t)MAX_DIM * MAX_DIM, sizeof(LONG));
    if (p.ocekivano == NULL) {
        printf("[UR] GRESKA: nema memorije\n");
        return 1;
    }
    if (mrezaInit() != 0) {
        free((void *)p.ocekivano);
        return 1;
    }
    p.sock = poveziSe(argv[1], PORT_UR);
    if (p.sock == INVALID_SOCKET) {
        mrezaKraj();
        free((void *)p.ocekivano);
        return 1;
    }

    pocetak = GetTickCount64();
    if (!bezOdgovora) {
        tr = CreateThread(NULL, 0, nitTR, &p, 0, NULL);
        if (tr == NULL) {
            printf("[UR] GRESKA: CreateThread %lu\n", GetLastError());
            closesocket(p.sock);
            mrezaKraj();
            free((void *)p.ocekivano);
            return 1;
        }
    }

    poslato = posaljiSve(&p, sirina, visina, razmakMs);
    shutdown(p.sock, SD_SEND);          /* "vise ne saljem", odgovori i dalje stizu */
    if (tr != NULL) {
        sacekajTR(tr, &p);
        CloseHandle(tr);
    }
    trajanje = (double)(GetTickCount64() - pocetak) / 1000.0;

    if (bezOdgovora) {
        ok = poslato == p.brojZahtjeva;
        printf("[UR %lu] poslato=%d/%d, odgovori se ne cekaju, trajanje=%.1f s -> %s\n",
               GetCurrentProcessId(), poslato, p.brojZahtjeva, trajanje, ok ? "OK" : "GRESKA");
    } else {
        ok = p.primljeno == p.brojZahtjeva && p.greske == 0;
        printf("[UR %lu] poslato=%d, primljeno=%ld/%d, gresaka=%ld, trajanje=%.1f s -> %s\n",
               GetCurrentProcessId(), poslato, p.primljeno, p.brojZahtjeva, p.greske,
               trajanje, ok ? "OK" : "GRESKA");
    }

    closesocket(p.sock);
    mrezaKraj();
    free((void *)p.ocekivano);
    return ok ? 0 : 1;
}
