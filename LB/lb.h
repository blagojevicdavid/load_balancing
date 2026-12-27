/* lb.h - strukture i globalno stanje Load Balancer-a.

   PRAVILA ZAKLJUCAVANJA
     Q.cs             head, tail, count reda Q               (kb_* funkcije)
     evidencijaWR.cs  mapa radnika, stanje i trenutni svakog
                      radnika, lista cekanja (TA, TM, H, main)
     korisnici.cs     mapa korisnika                         (hm_* funkcije)
     ctx->cs          slanje na soket jednog korisnika       (H, TA)
   Nit nikad ne drzi dvije kriticne sekcije. Mrezni pozivi i cekanja su uvijek
   izvan njih, osim slanja slike pod ctx->cs. */
#ifndef LB_H
#define LB_H

#include "../common/mreza.h"
#include "../common/hashmapa.h"
#include "../common/kruzni_bafer.h"

typedef enum { WR_POKRECE_SE, WR_SLOBODAN, WR_ZAUZET, WR_GASI_SE } StanjeRadnika;

typedef struct KontekstKorisnika {      /* jedan po konekciji korisnika */
    SOCKET           sock;
    CRITICAL_SECTION cs;                /* stiti slanje na sock i polje prekinut */
    int              prekinut;          /* 1 = slanje nije uspjelo, vise se ne salje */
    volatile LONG    brojZahtjeva;      /* broj referenci: 1 za konekciju + 1 po zahtjevu */
} KontekstKorisnika;

typedef struct {                        /* jedan WR proces */
    int           id;
    SOCKET        sock;                 /* pise samo nit H, cita samo TA */
    HANDLE        proces;
    StanjeRadnika stanje;
    Zahtjev       posao;                /* memorija na koju pokazuje trenutni */
    Zahtjev      *trenutni;             /* posao u obradi ili NULL */
    unsigned char *slika;               /* gotova slika: TA je preda niti H, H je oslobadja */
    HANDLE        semSlobodan;          /* zeton: posao je gotov, ili gasenje (init 1, max 4) */
    HANDLE        nit;                  /* nit H ovog radnika */
    int           obradio;              /* broj zavrsenih poslova, za ispis */
} Radnik;

/* Parametri (komandna linija) */
extern int gPV;
extern int gMaxWR;                      /* 2 * gPV */
extern int gIntervalMs;
extern int gObradaMs;
extern int gNeSalji;

/* Zajednicko stanje */
extern HashMapa      evidencijaWR;      /* SOCKET -> Radnik* */
extern HashMapa      korisnici;         /* SOCKET -> KontekstKorisnika* */
extern KruzniBafer   Q;
extern SOCKET        gListenUR;
extern SOCKET        gListenWR;
extern volatile LONG gKrajPrijema;      /* 1 = TU zavrsava, primljeno se jos obradjuje */
extern volatile LONG gKraj;             /* 1 = sve niti treba da zavrse */
extern volatile LONG gPrimljeno;
extern volatile LONG gObradjeno;
extern volatile LONG gIzgubljeno;       /* nije uspjelo ni poslije MAX_POKUSAJA, ili prekid */

/* Niti */
DWORD WINAPI nitTU(LPVOID param);
DWORD WINAPI nitTA(LPVOID param);
DWORD WINAPI nitTM(LPVOID param);
DWORD WINAPI nitH(LPVOID param);        /* param: Radnik* */

/* evidencija.c */
int     evidencijaInit(void);
void    evidencijaUnisti(void);
int     pokreniWR(void);                          /* 0 ili -1 */
Radnik *dodajRadnika(SOCKET s, DWORD pid);        /* preuzima s; NULL ako je odbijen */
void    ukloniRadnika(Radnik *r);                 /* samo TA, a poslije njenog kraja main */
int     ugasiJednog(void);                        /* id radnika ili 0 */
void    ocistiPending(void);
void    prebrojRadnike(int *aktivni, int *ukupno);
void    ugasiSve(void);                           /* kraj rada, kad TA i TM vise ne rade */

/* korisnik.c */
void    oslobodiRef(KontekstKorisnika *ctx);
void    posaljiKorisniku(KontekstKorisnika *ctx, int sirina, int visina,
                         const unsigned char *slika);
void    prekiniKorisnika(KontekstKorisnika *ctx);

#endif
