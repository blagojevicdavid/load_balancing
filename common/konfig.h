/* konfig.h - konstante cijelog sistema (podrazumijevane vrijednosti). */
#ifndef KONFIG_H
#define KONFIG_H

/* Mora biti definisano prije <winsock2.h>: select() tada prati do 1024 soketa.
   Zato svaki fajl prvo ukljucuje konfig.h (direktno ili preko mreza.h). */
#ifndef FD_SETSIZE
#define FD_SETSIZE         1024
#endif

#define PORT_UR            5059    /* LB slusa korisnike */
#define PORT_WR            5060    /* LB slusa radnike */
#define LB_HOST            "127.0.0.1"

#define PV                 20      /* kapacitet reda Q (parametar --pv) */
#define PV_MAX             500     /* 2*PV radnika mora stati u FD_SETSIZE */
#define POCETNO_WR         1       /* broj radnika na pocetku (parametar --wr) */
#define MAX_WR             (2 * PV)/* podrazumijevano; u radu se koristi 2*gPV */
#define PRAG_GORE          80      /* % popunjenosti: iznad ovoga raste broj WR */
#define PRAG_DOLE          30      /* % popunjenosti: ispod ovoga opada broj WR */
#define INTERVAL_TM_MS     1000    /* korak skaliranja (parametar --interval) */
#define WR_OBRADA_MS       100     /* simulirano trajanje obrade (parametar --obrada) */

#define BROJ_KANTI         64      /* hash mapa, fiksno, bez rehash-a */
#define MAX_DIM            1000    /* sirina i visina su u [1, MAX_DIM] */

#define SELECT_TIMEOUT_MS  100     /* koliko cesto niti provjeravaju gKraj */
#define HELLO_TIMEOUT_MS   2000    /* rok da se povezani radnik predstavi */
#define PRIJEM_TIMEOUT_MS  5000    /* rok da stigne ostatak zapocete poruke */
#define SLANJE_TIMEOUT_MS  2000    /* rok za slanje korisniku koji ne cita */
#define CEKANJE_WR_MS      5000    /* rok da se WR proces sam zavrsi */
#define DOVRSAVANJE_MS     10000   /* poslije Ctrl+C: rok da se dovrse primljeni zahtjevi */
#define MAX_POKUSAJA       3       /* koliko radnika smije pasti na istom zahtjevu */

#endif
