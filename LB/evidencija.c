/* evidencija.c - zivotni vijek WR procesa: pokretanje, lista cekanja, uklanjanje.
   Lista cekanja (pending) su procesi koji su pokrenuti, a jos se nisu javili sa HELLO.
   Stiti je ista kriticna sekcija kao i mapu radnika, pa je njihov zbir uvijek tacan. */
#include "lb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    DWORD  pid;
    HANDLE proces;
} Pending;

static Pending *pending;                /* gMaxWR zapisa */
static int      brojPending;
static char     putanjaWR[MAX_PATH];

int evidencijaInit(void)
{
    char *kosa;
    DWORD n = GetModuleFileNameA(NULL, putanjaWR, MAX_PATH);

    /* WR.exe je u istom folderu kao LB.exe */
    kosa = strrchr(putanjaWR, '\\');
    if (n == 0 || n >= MAX_PATH || kosa == NULL ||
        strcpy_s(kosa + 1, MAX_PATH - (size_t)(kosa + 1 - putanjaWR), "WR.exe") != 0) {
        printf("GRESKA: putanja do WR.exe\n");
        return -1;
    }
    pending = (Pending *)calloc((size_t)gMaxWR, sizeof(Pending));
    if (pending == NULL)
        return -1;
    brojPending = 0;
    if (hm_init(&evidencijaWR, BROJ_KANTI) != 0) {
        free(pending);
        return -1;
    }
    return 0;
}

void evidencijaUnisti(void)
{
    hm_unisti(&evidencijaWR);
    free(pending);
    pending = NULL;
}

/* Ceka kraj procesa. Prisilno ga zavrsava samo ako ne reaguje, da ne ostane zaostao
   proces (WR nema nikakvo stanje koje dijeli sa drugima, pa je to bezbjedno). */
static void sacekajProces(HANDLE proces)
{
    if (WaitForSingleObject(proces, CEKANJE_WR_MS) == WAIT_TIMEOUT) {
        printf("GRESKA: WR se ne gasi, prisilno zavrsavam\n");
        TerminateProcess(proces, 1);
        WaitForSingleObject(proces, CEKANJE_WR_MS);
    }
    CloseHandle(proces);
}

int pokreniWR(void)
{
    char komanda[MAX_PATH + 64];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    int upisan = 0;

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    sprintf_s(komanda, sizeof(komanda), "\"%s\" %s %d %d",
              putanjaWR, LB_HOST, PORT_WR, gObradaMs);

    /* CREATE_SUSPENDED: proces krece tek kad je upisan u listu cekanja, pa HELLO ne moze
         stici prije upisa.
       CREATE_NEW_PROCESS_GROUP: Ctrl+C u konzoli dobija samo LB, koji radnike gasi uredno. */
    if (!CreateProcessA(putanjaWR, komanda, NULL, NULL, FALSE,
                        CREATE_SUSPENDED | CREATE_NEW_PROCESS_GROUP, NULL, NULL, &si, &pi)) {
        printf("GRESKA: CreateProcess %s (%lu)\n", putanjaWR, GetLastError());
        return -1;
    }

    EnterCriticalSection(&evidencijaWR.cs);
    if (brojPending < gMaxWR) {
        pending[brojPending].pid = pi.dwProcessId;
        pending[brojPending].proces = pi.hProcess;
        brojPending++;
        upisan = 1;
    }
    LeaveCriticalSection(&evidencijaWR.cs);

    if (!upisan || ResumeThread(pi.hThread) == (DWORD)-1) {
        printf("GRESKA: WR nije pokrenut\n");
        TerminateProcess(pi.hProcess, 1);   /* ako je u listi, uklanja ga ocistiPending */
        if (!upisan)
            CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        return -1;
    }
    CloseHandle(pi.hThread);
    return 0;
}

/* Pozivalac drzi evidencijaWR.cs. NULL ako takav proces nismo pokrenuli. */
static HANDLE ukloniPending_unlocked(DWORD pid)
{
    int i;
    for (i = 0; i < brojPending; i++) {
        if (pending[i].pid == pid) {
            HANDLE h = pending[i].proces;
            pending[i] = pending[--brojPending];
            return h;
        }
    }
    return NULL;
}

/* Uklanja procese koji su zavrsili prije nego sto su se javili. Inace bi se zauvijek
   racunali kao aktivni. */
void ocistiPending(void)
{
    int i, uklonjeno = 0;

    EnterCriticalSection(&evidencijaWR.cs);
    for (i = 0; i < brojPending; ) {
        if (WaitForSingleObject(pending[i].proces, 0) == WAIT_OBJECT_0) {   /* samo provjera */
            CloseHandle(pending[i].proces);
            pending[i] = pending[--brojPending];
            uklonjeno++;
        } else {
            i++;
        }
    }
    LeaveCriticalSection(&evidencijaWR.cs);
    if (uklonjeno > 0)
        printf("[TM] GRESKA: %d WR zavrsio prije povezivanja\n", uklonjeno);
}

Radnik *dodajRadnika(SOCKET s, DWORD pid)
{
    static int sljedeciRadnik = 0;      /* koristi samo TA */
    HANDLE proces = NULL;
    int uMapi = 0;
    Radnik *r = (Radnik *)calloc(1, sizeof(Radnik));

    if (r != NULL)
        r->semSlobodan = CreateSemaphore(NULL, 1, 4, NULL);
    if (r == NULL || r->semSlobodan == NULL) {
        printf("[TA] GRESKA: nema memorije za radnika\n");
        free(r);
        closesocket(s);                 /* WR se gasi, a iz liste cekanja ga uklanja TM */
        return NULL;
    }
    r->id = ++sljedeciRadnik;
    r->sock = s;
    r->stanje = WR_SLOBODAN;

    /* Prelaz lista cekanja -> mapa je jedan korak: TM nikad ne vidi radnika koji nije ni u
       jednoj evidenciji, pa ne moze pokrenuti proces viska. */
    EnterCriticalSection(&evidencijaWR.cs);
    proces = ukloniPending_unlocked(pid);
    if (proces != NULL) {
        r->proces = proces;
        uMapi = hm_put_unlocked(&evidencijaWR, s, r) == 0;
    }
    LeaveCriticalSection(&evidencijaWR.cs);

    if (!uMapi) {
        printf("[TA] GRESKA: radnik (PID %lu) odbijen\n", pid);
        closesocket(s);
        if (proces != NULL)
            sacekajProces(proces);
        CloseHandle(r->semSlobodan);
        free(r);
        return NULL;
    }

    r->nit = CreateThread(NULL, 0, nitH, r, 0, NULL);
    if (r->nit == NULL) {
        printf("[TA] GRESKA: CreateThread %lu\n", GetLastError());
        ukloniRadnika(r);
        return NULL;
    }
    return r;
}

/* Posao radnika koji je pao vraca se na pocetak Q, da ga uzme drugi radnik. Zahtjev na
   kome padne MAX_POKUSAJA radnika se odbacuje, inace bi ih obarao unedogled. */
static void zbrini(Radnik *r)
{
    Zahtjev z = r->posao;

    r->trenutni = NULL;
    z.pokusaja++;
    if (!gKraj && z.pokusaja < MAX_POKUSAJA) {
        printf("[TA] radnik id=%d je pao, reqId=%d vracen u red\n", r->id, z.reqId);
        kb_vrati(&Q, &z);               /* referenca na korisnika ide sa zahtjevom */
        return;
    }
    InterlockedIncrement(&gIzgubljeno);
    if (gKraj) {
        printf("[LB] prekinut gasenjem: reqId=%d (radnik id=%d)\n", z.reqId, r->id);
    } else {
        printf("GRESKA: reqId=%d odbacen poslije %d pokusaja\n", z.reqId, z.pokusaja);
        prekiniKorisnika(z.kontekst);
    }
    oslobodiRef(z.kontekst);
}

void ukloniRadnika(Radnik *r)
{
    EnterCriticalSection(&evidencijaWR.cs);
    r->stanje = WR_GASI_SE;
    LeaveCriticalSection(&evidencijaWR.cs);

    /* Dva zetona: H moze cekati na vrhu petlje (treba joj oba) ili na redu Q (treba joj
       jedan). Ako je vec izasla, zetoni samo ostaju neiskoristeni. */
    ReleaseSemaphore(r->semSlobodan, 2, NULL);
    if (r->nit != NULL) {
        WaitForSingleObject(r->nit, INFINITE);
        CloseHandle(r->nit);
    }

    /* H vise ne radi, pa je trenutni konacan. */
    if (r->trenutni != NULL)
        zbrini(r);

    closesocket(r->sock);
    sacekajProces(r->proces);

    /* Iz mape izlazi tek kad proces stvarno ne postoji (zbog granice 2*PV). */
    EnterCriticalSection(&evidencijaWR.cs);
    hm_remove_unlocked(&evidencijaWR, r->sock);
    LeaveCriticalSection(&evidencijaWR.cs);

    printf("[LB] radnik id=%d ugasen, obradio %d zahtjeva\n", r->id, r->obradio);
    CloseHandle(r->semSlobodan);
    free(r);
}

int ugasiJednog(void)
{
    int i, id = 0;

    EnterCriticalSection(&evidencijaWR.cs);
    for (i = 0; i < evidencijaWR.velicina && id == 0; i++) {
        Cvor *c;
        for (c = evidencijaWR.kante[i]; c != NULL; c = c->sljedeci) {
            Radnik *r = (Radnik *)c->vrijednost;
            if (r->stanje == WR_SLOBODAN) {
                r->stanje = WR_GASI_SE;
                /* Zeton za izlaz niti H. Pusta se ovdje (ne blokira), jer poslije
                   izlaska iz sekcije TA moze osloboditi r. */
                ReleaseSemaphore(r->semSlobodan, 1, NULL);
                id = r->id;
                break;
            }
        }
    }
    LeaveCriticalSection(&evidencijaWR.cs);
    return id;
}

/* aktivni = pokrecu se + slobodni + zauzeti;  ukupno = aktivni + oni koji se gase */
void prebrojRadnike(int *aktivni, int *ukupno)
{
    int i;

    EnterCriticalSection(&evidencijaWR.cs);
    *aktivni = brojPending;
    *ukupno = brojPending + evidencijaWR.broj;
    for (i = 0; i < evidencijaWR.velicina; i++) {
        Cvor *c;
        for (c = evidencijaWR.kante[i]; c != NULL; c = c->sljedeci)
            if (((Radnik *)c->vrijednost)->stanje != WR_GASI_SE)
                (*aktivni)++;
    }
    LeaveCriticalSection(&evidencijaWR.cs);
}

void ugasiSve(void)
{
    SOCKET snimak[FD_SETSIZE];
    int i, n = hm_kopirajKljuceve(&evidencijaWR, snimak, FD_SETSIZE);

    for (i = 0; i < n; i++)
        ukloniRadnika((Radnik *)hm_get(&evidencijaWR, snimak[i]));

    /* TA i TM vise ne rade, pa listu cekanja dira samo main. Listen soket je vec
       zatvoren, zato ovi procesi gube vezu i sami se zavrsavaju. */
    while (brojPending > 0)
        sacekajProces(pending[--brojPending].proces);
}
