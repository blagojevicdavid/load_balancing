/* WR - radnik (nit TW). Pokrece ga LB: WR.exe <host> <port> <obrada_ms>
   Predstavi se PID-om, pa u petlji: JOB -> generisi sliku -> DONE. SHUTDOWN zavrsava proces. */
#include "../common/mreza.h"
#include <stdio.h>
#include <stdlib.h>

/* Slika je ravan niz: piksel (red i, kolona j) je na mjestu i * sirina + j. */
static void generisiSliku(unsigned char *slika, int sirina, int visina)
{
    int i, j;
    for (i = 0; i < visina; i++)
        for (j = 0; j < sirina; j++)
            slika[i * sirina + j] = (unsigned char)(rand() % 10);
}

/* 0 = posao zavrsen, -1 = greska. */
static int obradiPosao(SOCKET s, const RadnikPoruka *m, int obradaMs)
{
    int n, r;
    unsigned char *slika;

    if (!dimenzijeIspravne(m->sirina, m->visina))
        return -1;
    n = m->sirina * m->visina;
    slika = (unsigned char *)malloc((size_t)n);
    if (slika == NULL) {
        printf("[WR %lu] GRESKA: nema memorije\n", GetCurrentProcessId());
        return -1;
    }
    generisiSliku(slika, m->sirina, m->visina);
    Sleep((DWORD)obradaMs);     /* simulacija duze obrade */

    r = posaljiRadnikPoruku(s, MSG_DONE, m->reqId, m->sirina, m->visina);
    if (r == 0)
        r = sendAll(s, (const char *)slika, n);
    free(slika);
    return r;
}

int main(int argc, char **argv)
{
    SOCKET s;
    RadnikPoruka m;
    int obradaMs, kod = 0;

    if (argc != 4 || atoi(argv[2]) <= 0 || atoi(argv[3]) < 0) {
        printf("Upotreba: WR.exe <host> <port> <obrada_ms>  (pokrece ga LB)\n");
        return 1;
    }
    obradaMs = atoi(argv[3]);
    srand((unsigned)(GetCurrentProcessId() ^ GetTickCount()));

    if (mrezaInit() != 0)
        return 1;
    s = poveziSe(argv[1], atoi(argv[2]));
    if (s == INVALID_SOCKET) {
        mrezaKraj();
        return 1;
    }

    if (posaljiRadnikPoruku(s, MSG_HELLO, (int)GetCurrentProcessId(), 0, 0) != 0)
        kod = 1;
    while (kod == 0) {
        if (primiRadnikPoruku(s, &m) != 0)      /* LB je zatvorio vezu */
            break;
        if (m.tip == MSG_SHUTDOWN)
            break;
        if (m.tip != MSG_JOB || obradiPosao(s, &m, obradaMs) != 0)
            kod = 1;
    }

    closesocket(s);
    mrezaKraj();
    return kod;
}
