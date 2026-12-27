/* nit_tm.c - TM u svakom intervalu cita popunjenost Q i mijenja broj radnika:
     iznad PRAG_GORE  -> pokrece jedan novi WR, do najvise 2*PV
     ispod PRAG_DOLE  -> gasi jedan slobodan WR, dok ne ostane jedan
     izmedju          -> broj se ne mijenja */
#include "lb.h"
#include <stdio.h>
#include <share.h>

#define LOG_FAJL "lb_log.csv"

/* Ceka interval u kratkim koracima, da gasenje LB-a ne ceka cijeli interval. */
static void sacekajInterval(void)
{
    ULONGLONG sada = GetTickCount64();
    ULONGLONG kraj = sada + (ULONGLONG)gIntervalMs;
    while (sada < kraj && !gKraj) {
        ULONGLONG preostalo = kraj - sada;
        Sleep(preostalo < SELECT_TIMEOUT_MS ? (DWORD)preostalo : SELECT_TIMEOUT_MS);
        sada = GetTickCount64();
    }
}

static void upisiLog(FILE *f, ULONGLONG pocetak, int count, int procenat)
{
    int aktivni, ukupno;
    prebrojRadnike(&aktivni, &ukupno);
    fprintf(f, "%.1f,%d,%d,%d,%d,%ld,%ld\n",
            (double)(GetTickCount64() - pocetak) / 1000.0,
            count, procenat, aktivni, ukupno, gPrimljeno, gObradjeno);
    fflush(f);
}

static void skaliraj(int procenat)
{
    int aktivni, ukupno;
    prebrojRadnike(&aktivni, &ukupno);

    /* Granica 2*PV se poredi sa ukupnim brojem (i oni koji se pokrecu ili gase), pa
       procesa nikad nema vise. aktivni == 0 je moguce samo ako je posljednji WR pao. */
    if ((procenat > PRAG_GORE || aktivni == 0) && ukupno < gMaxWR) {
        if (pokreniWR() == 0)
            printf("[TM] Q=%d%%, pokrenut WR, aktivnih=%d\n", procenat, aktivni + 1);
    } else if (procenat < PRAG_DOLE && aktivni > 1) {
        int id = ugasiJednog();
        if (id != 0)
            printf("[TM] Q=%d%%, gasim WR id=%d, aktivnih=%d\n", procenat, id, aktivni - 1);
    }
}

DWORD WINAPI nitTM(LPVOID param)
{
    ULONGLONG pocetak = GetTickCount64();
    FILE *f;
    (void)param;

    f = _fsopen(LOG_FAJL, "w", _SH_DENYWR);     /* drugi ga smiju citati dok LB radi */
    if (f == NULL) {
        printf("[TM] GRESKA: ne mogu otvoriti %s, nastavljam bez loga\n", LOG_FAJL);
    } else {
        fprintf(f, "t_s,q_count,q_pct,wr_aktivni,wr_ukupno,primljeno,obradjeno\n");
        upisiLog(f, pocetak, 0, 0);
    }

    for (;;) {
        int count, procenat;
        sacekajInterval();
        if (gKraj)
            break;
        ocistiPending();
        count = kb_count(&Q);
        procenat = count * 100 / gPV;
        skaliraj(procenat);
        if (f != NULL)
            upisiLog(f, pocetak, count, procenat);
    }

    if (f != NULL)
        fclose(f);
    return 0;
}
