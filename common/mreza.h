/* mreza.h - Winsock pomocne funkcije zajednicke za UR, LB i WR. */
#ifndef MREZA_H
#define MREZA_H

#include "konfig.h"
#include <winsock2.h>
#include <windows.h>
#include "protokol.h"

/* Funkcije koje vracaju int: 0 = uspjeh, -1 = greska (ili zatvorena veza). */

int    mrezaInit(void);             /* WSAStartup */
void   mrezaKraj(void);             /* WSACleanup */

SOCKET napraviListenSoket(int port);            /* INVALID_SOCKET kod greske */
SOCKET prihvatiVezu(SOCKET listenSoket);        /* INVALID_SOCKET ako nema veze */
SOCKET poveziSe(const char *host, int port);    /* INVALID_SOCKET kod greske */
int    postaviTimeout(SOCKET s, int opcija, int ms);  /* SO_RCVTIMEO / SO_SNDTIMEO */

/* TCP je tok bajtova: petlje dok se ne prenese tacno n bajtova. */
int    sendAll(SOCKET s, const char *buf, int n);
int    recvAll(SOCKET s, char *buf, int n);

int    posaljiZahtjevPoruku(SOCKET s, int sirina, int visina);
int    primiZahtjevPoruku(SOCKET s, int *sirina, int *visina);
int    posaljiRadnikPoruku(SOCKET s, MsgTip tip, int reqId, int sirina, int visina);
int    primiRadnikPoruku(SOCKET s, RadnikPoruka *m);

/* 1 ako su obje dimenzije u [1, MAX_DIM]. */
int    dimenzijeIspravne(int sirina, int visina);

#endif
