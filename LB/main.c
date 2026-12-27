/* LB - Load Balancer: inicijalizacija, pokretanje niti i uredno gasenje.
   LB.exe [--pv N] [--wr N] [--interval ms] [--obrada ms] [--ne-salji] */
#include "lb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <crtdbg.h>

int gPV = PV;
int gMaxWR = MAX_WR;
int gIntervalMs = INTERVAL_TM_MS;
int gObradaMs = WR_OBRADA_MS;
int gNeSalji = 0;

HashMapa      evidencijaWR;
HashMapa      korisnici;
KruzniBafer   Q;
SOCKET        gListenUR = INVALID_SOCKET;
SOCKET        gListenWR = INVALID_SOCKET;
volatile LONG gKrajPrijema = 0;
volatile LONG gKraj = 0;
volatile LONG gPrimljeno = 0;
volatile LONG gObradjeno = 0;
volatile LONG gIzgubljeno = 0;

static int    pocetnoWR = POCETNO_WR;
static HANDLE semKraj;                  /* main ceka na njemu, budi ga Ctrl+C */

static BOOL WINAPI naCtrlC(DWORD dogadjaj)
{
    if (dogadjaj != CTRL_C_EVENT && dogadjaj != CTRL_BREAK_EVENT)
        return FALSE;
    ReleaseSemaphore(semKraj, 1, NULL);
    return TRUE;
}

/* Cita cijeli broj iz [min, max] koji slijedi iza opcije. 0 ili -1. */
static int procitajBroj(int argc, char **argv, int *i, int min, int max, int *vrijednost)
{
    char *kraj;
    long v;
    if (*i + 1 >= argc)
        return -1;
    v = strtol(argv[++*i], &kraj, 10);
    if (*kraj != '\0' || kraj == argv[*i] || v < min || v > max)
        return -1;
    *vrijednost = (int)v;
    return 0;
}

static int procitajArgumente(int argc, char **argv)
{
    int i, r = 0;
    for (i = 1; i < argc && r == 0; i++) {
        if (strcmp(argv[i], "--ne-salji") == 0)
            gNeSalji = 1;
        else if (strcmp(argv[i], "--pv") == 0)
            r = procitajBroj(argc, argv, &i, 1, PV_MAX, &gPV);
        else if (strcmp(argv[i], "--wr") == 0)
            r = procitajBroj(argc, argv, &i, 1, 2 * PV_MAX, &pocetnoWR);
        else if (strcmp(argv[i], "--interval") == 0)
            r = procitajBroj(argc, argv, &i, 1, 3600000, &gIntervalMs);
        else if (strcmp(argv[i], "--obrada") == 0)
            r = procitajBroj(argc, argv, &i, 0, 60000, &gObradaMs);
        else
            r = -1;
    }
    gMaxWR = 2 * gPV;
    if (r != 0 || pocetnoWR > gMaxWR) {
        printf("Upotreba: LB.exe [--pv 1..%d] [--wr 1..2*PV] [--interval ms] "
               "[--obrada ms] [--ne-salji]\n", PV_MAX);
        return -1;
    }
    return 0;
}

/* Oslobadja sve sto je ostalo vezano za korisnike. Niti vise ne rade. */
static void oslobodiKorisnike(void)
{
    SOCKET snimak[FD_SETSIZE];
    Zahtjev z;
    int i, n;

    while (kb_count(&Q) > 0) {          /* neobradjeni zahtjevi drze reference */
        kb_pop(&Q, &z);
        oslobodiRef(z.kontekst);
    }
    n = hm_kopirajKljuceve(&korisnici, snimak, FD_SETSIZE);
    for (i = 0; i < n; i++)
        oslobodiRef((KontekstKorisnika *)hm_remove(&korisnici, snimak[i]));
}

static int pokreniNit(LPTHREAD_START_ROUTINE funkcija, HANDLE *niti, int *brojNiti)
{
    HANDLE h = CreateThread(NULL, 0, funkcija, NULL, 0, NULL);
    if (h == NULL) {
        printf("GRESKA: CreateThread %lu\n", GetLastError());
        return -1;
    }
    niti[(*brojNiti)++] = h;
    return 0;
}

/* Poslije kraja prijema ceka da se obradi sve sto je primljeno. Prekida je istek roka
   ili drugi Ctrl+C. */
static void dovrsiPrimljene(void)
{
    ULONGLONG kraj = GetTickCount64() + DOVRSAVANJE_MS;

    printf("[LB] dovrsavam primljene zahtjeve (jos jedan Ctrl+C prekida odmah)\n");
    while (gObradjeno + gIzgubljeno < gPrimljeno && GetTickCount64() < kraj)
        if (WaitForSingleObject(semKraj, SELECT_TIMEOUT_MS) == WAIT_OBJECT_0)
            break;
}

static int radi(void)
{
    HANDLE niti[3];
    int i, brojNiti = 0, kod = 0, uRedu;

    if (pokreniNit(nitTU, niti, &brojNiti) != 0 || pokreniNit(nitTA, niti, &brojNiti) != 0)
        kod = 1;
    for (i = 0; i < pocetnoWR && kod == 0; i++)
        if (pokreniWR() != 0)
            kod = 1;
    /* TM krece posljednja, da od prvog mjerenja vidi pocetne radnike. */
    if (kod == 0 && pokreniNit(nitTM, niti, &brojNiti) != 0)
        kod = 1;

    if (kod == 0) {
        printf("[LB] radi na portu %d: PV=%d, maxWR=%d, interval=%d ms, obrada=%d ms%s\n",
               PORT_UR, gPV, gMaxWR, gIntervalMs, gObradaMs,
               gNeSalji ? ", bez slanja slika" : "");
        printf("[LB] Ctrl+C za kraj\n");
        WaitForSingleObject(semKraj, INFINITE);
    }

    /* TU prva zavrsava (mozda ceka mjesto u punom Q), da se broj primljenih ustali. */
    InterlockedExchange(&gKrajPrijema, 1);
    kb_zatvori(&Q);
    if (brojNiti > 0)
        WaitForSingleObject(niti[0], INFINITE);
    if (kod == 0)
        dovrsiPrimljene();
    printf("[LB] gasenje...\n");

    /* zastavica, sacekaj niti, pa ugasi radnike */
    InterlockedExchange(&gKraj, 1);
    if (brojNiti > 0)
        WaitForMultipleObjects((DWORD)brojNiti, niti, TRUE, INFINITE);
    for (i = 0; i < brojNiti; i++)
        CloseHandle(niti[i]);
    closesocket(gListenUR);
    closesocket(gListenWR);
    ugasiSve();
    uRedu = kb_count(&Q);
    oslobodiKorisnike();

    printf("[LB] kraj: primljeno=%ld, obradjeno=%ld, izgubljeno=%ld, ostalo u Q=%d\n",
           gPrimljeno, gObradjeno, gIzgubljeno, uRedu);
    return kod;
}

int main(int argc, char **argv)
{
    int kod = 1;

    setvbuf(stdout, NULL, _IONBF, 0);   /* ispis odmah, i kad je preusmjeren u fajl */
    if (procitajArgumente(argc, argv) != 0)
        return 1;

    semKraj = CreateSemaphore(NULL, 0, 100, NULL);
    /* Prvi poziv vraca obradu Ctrl+C ako ju je roditeljski proces iskljucio. */
    if (semKraj == NULL || !SetConsoleCtrlHandler(NULL, FALSE) ||
        !SetConsoleCtrlHandler(naCtrlC, TRUE)) {
        printf("GRESKA: priprema gasenja %lu\n", GetLastError());
        return 1;
    }
    if (mrezaInit() != 0)
        return 1;

    gListenUR = napraviListenSoket(PORT_UR);
    gListenWR = gListenUR != INVALID_SOCKET ? napraviListenSoket(PORT_WR) : INVALID_SOCKET;
    if (gListenWR == INVALID_SOCKET) {
        printf("GRESKA: LB nije pokrenut (da li vec radi drugi?)\n");
        if (gListenUR != INVALID_SOCKET)
            closesocket(gListenUR);
    } else if (evidencijaInit() == 0) {
        if (hm_init(&korisnici, BROJ_KANTI) == 0) {
            if (kb_init(&Q, gPV, gMaxWR) == 0) {
                kod = radi();
                kb_unisti(&Q);
            }
            hm_unisti(&korisnici);
        }
        evidencijaUnisti();
    }
    mrezaKraj();
    CloseHandle(semKraj);

#ifdef _DEBUG
    /* Provjera curenja: izvjestaj ide na stdout, pored ostalog ispisa. */
    _CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_WARN, _CRTDBG_FILE_STDOUT);
    printf("[LB] curenje memorije: %s\n", _CrtDumpMemoryLeaks() ? "IMA" : "nema");
#endif
    return kod;
}
