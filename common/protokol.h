/* protokol.h - format poruka izmedju UR, LB i WR.
   Sva int polja putuju u mreznom poretku (htonl/ntohl), konverziju radi samo mreza.c.
   pack(1) iskljucuje dopunu, pa je raspored bajtova isti na obje strane veze. */
#ifndef PROTOKOL_H
#define PROTOKOL_H

typedef enum { MSG_JOB = 1, MSG_DONE, MSG_SHUTDOWN, MSG_HELLO } MsgTip;

#pragma pack(push, 1)

/* UR <-> LB, 8 B. U odgovoru iza nje ide slika: sirina*visina bajtova (boje 0-9). */
typedef struct {
    int sirina;
    int visina;
} ZahtjevPoruka;

/* LB <-> WR, 13 B. Iza MSG_DONE ide slika: sirina*visina bajtova. */
typedef struct {
    char tip;       /* MsgTip */
    int  reqId;     /* kod MSG_HELLO: PID procesa radnika */
    int  sirina;
    int  visina;
} RadnikPoruka;

#pragma pack(pop)

/* Provjera velicina pri prevodjenju (niz negativne duzine je greska). */
typedef char provjeraZahtjevPoruka[(sizeof(ZahtjevPoruka) == 8) ? 1 : -1];
typedef char provjeraRadnikPoruka[(sizeof(RadnikPoruka) == 13) ? 1 : -1];

#endif
