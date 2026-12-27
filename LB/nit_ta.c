/* nit_ta.c - TA prihvata radnike (port 5060), prima gotove slike i
   predaje ih niti H tog radnika, koja ih salje korisniku. TA zato nikad ne ceka korisnika. */
#include "lb.h"
#include <stdio.h>
#include <stdlib.h>

static void prihvatiRadnika(void)
{
    RadnikPoruka m;
    Radnik *r;
    SOCKET s = prihvatiVezu(gListenWR);

    if (s == INVALID_SOCKET)
        return;
    if (postaviTimeout(s, SO_RCVTIMEO, HELLO_TIMEOUT_MS) != 0 ||
        primiRadnikPoruku(s, &m) != 0 || m.tip != MSG_HELLO ||
        postaviTimeout(s, SO_RCVTIMEO, PRIJEM_TIMEOUT_MS) != 0) {
        printf("[TA] GRESKA: veza na portu %d bez HELLO, odbijena\n", PORT_WR);
        closesocket(s);
        return;
    }
    r = dodajRadnika(s, (DWORD)m.reqId);
    if (r != NULL)
        printf("[TA] radnik id=%d povezan (PID %lu)\n", r->id, (DWORD)m.reqId);
}

/* 0 = rezultat predat niti H, -1 = veza sa radnikom je zatvorena ili neispravna. */
static int primiRezultat(Radnik *r)
{
    RadnikPoruka m;
    Zahtjev *z;
    unsigned char *slika;
    int n, predataSlika;

    if (primiRadnikPoruku(r->sock, &m) != 0)
        return -1;

    EnterCriticalSection(&evidencijaWR.cs);
    z = r->trenutni;
    predataSlika = r->slika != NULL;
    LeaveCriticalSection(&evidencijaWR.cs);
    /* Radnik smije vratiti samo ono sto mu je poslato. */
    if (m.tip != MSG_DONE || z == NULL || predataSlika || m.reqId != z->reqId ||
        m.sirina != z->sirina || m.visina != z->visina) {
        printf("[TA] GRESKA: neocekivana poruka radnika id=%d\n", r->id);
        return -1;
    }

    n = m.sirina * m.visina;
    slika = (unsigned char *)malloc((size_t)n);
    if (slika == NULL) {
        printf("[TA] GRESKA: nema memorije za sliku\n");
        return -1;
    }
    if (recvAll(r->sock, (char *)slika, n) != 0) {
        free(slika);
        return -1;
    }

    EnterCriticalSection(&evidencijaWR.cs);
    r->slika = slika;
    LeaveCriticalSection(&evidencijaWR.cs);
    ReleaseSemaphore(r->semSlobodan, 1, NULL);              /* budi H */
    return 0;
}

DWORD WINAPI nitTA(LPVOID param)
{
    SOCKET snimak[FD_SETSIZE];
    (void)param;

    while (!gKraj) {
        struct timeval tv = { 0, SELECT_TIMEOUT_MS * 1000 };
        fd_set rs;
        int i, r;
        int n = hm_kopirajKljuceve(&evidencijaWR, snimak, FD_SETSIZE - 1);

        FD_ZERO(&rs);
        FD_SET(gListenWR, &rs);
        for (i = 0; i < n; i++)
            FD_SET(snimak[i], &rs);

        r = select(0, &rs, NULL, NULL, &tv);
        if (r == SOCKET_ERROR) {
            printf("[TA] GRESKA: select %d\n", WSAGetLastError());
            Sleep(SELECT_TIMEOUT_MS);
            continue;
        }
        if (r == 0)
            continue;
        if (FD_ISSET(gListenWR, &rs))
            prihvatiRadnika();
        for (i = 0; i < n && !gKraj; i++) {
            Radnik *radnik;
            if (!FD_ISSET(snimak[i], &rs))
                continue;
            /* Radnike uklanja samo ova nit, pa je pokazivac siguran. */
            radnik = (Radnik *)hm_get(&evidencijaWR, snimak[i]);
            if (radnik != NULL && primiRezultat(radnik) != 0)
                ukloniRadnika(radnik);
        }
    }
    return 0;
}
