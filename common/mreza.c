/* mreza.c - Winsock pomocne funkcije. Jedino mjesto gdje se radi htonl/ntohl. */
#include "mreza.h"
#include <ws2tcpip.h>
#include <stdio.h>
#include <string.h>

int mrezaInit(void)
{
    WSADATA wsa;
    int r = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (r != 0) {
        printf("GRESKA: WSAStartup %d\n", r);
        return -1;
    }
    return 0;
}

void mrezaKraj(void)
{
    WSACleanup();
}

/* Poruka se salje kao zaglavlje pa slika (dva send-a). Sa Nagle-ovim algoritmom drugi
   dio moze cekati potvrdu prvog, pa ga iskljucujemo. Neuspjeh utice samo na brzinu. */
static void iskljuciNagle(SOCKET s)
{
    BOOL da = TRUE;
    if (setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&da, sizeof(da)) == SOCKET_ERROR)
        printf("UPOZORENJE: TCP_NODELAY %d\n", WSAGetLastError());
}

SOCKET napraviListenSoket(int port)
{
    struct sockaddr_in adr;
    BOOL   da = TRUE;
    u_long neblokirajuci = 1;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    if (s == INVALID_SOCKET) {
        printf("GRESKA: socket %d\n", WSAGetLastError());
        return INVALID_SOCKET;
    }

    memset(&adr, 0, sizeof(adr));
    adr.sin_family = AF_INET;
    adr.sin_port = htons((u_short)port);
    adr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   /* cijeli servis je na jednoj masini */

    /* Na Windows-u SO_REUSEADDR dozvoljava da dva procesa slusaju isti port. Smije
       postojati samo jedan LB, zato SO_EXCLUSIVEADDRUSE: drugom LB-u bind ne uspijeva. */
    if (setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&da, sizeof(da)) == SOCKET_ERROR ||
        bind(s, (struct sockaddr *)&adr, sizeof(adr)) == SOCKET_ERROR ||
        listen(s, SOMAXCONN) == SOCKET_ERROR ||
        /* accept nikad ne smije blokirati nit, ni kad klijent odustane poslije select-a */
        ioctlsocket(s, FIONBIO, &neblokirajuci) == SOCKET_ERROR) {
        printf("GRESKA: port %d nije dostupan (%d)\n", port, WSAGetLastError());
        closesocket(s);
        return INVALID_SOCKET;
    }
    return s;
}

SOCKET prihvatiVezu(SOCKET listenSoket)
{
    u_long blokirajuci = 0;
    SOCKET s = accept(listenSoket, NULL, NULL);

    if (s == INVALID_SOCKET) {
        if (WSAGetLastError() != WSAEWOULDBLOCK)
            printf("GRESKA: accept %d\n", WSAGetLastError());
        return INVALID_SOCKET;
    }
    /* Novi soket nasljedjuje neblokirajuci rezim, a nama treba blokirajuci. */
    if (ioctlsocket(s, FIONBIO, &blokirajuci) == SOCKET_ERROR) {
        printf("GRESKA: ioctlsocket %d\n", WSAGetLastError());
        closesocket(s);
        return INVALID_SOCKET;
    }
    iskljuciNagle(s);
    return s;
}

SOCKET poveziSe(const char *host, int port)
{
    struct sockaddr_in adr;
    SOCKET s;

    memset(&adr, 0, sizeof(adr));
    adr.sin_family = AF_INET;
    adr.sin_port = htons((u_short)port);
    if (inet_pton(AF_INET, host, &adr.sin_addr) != 1) {
        printf("GRESKA: neispravna IPv4 adresa '%s'\n", host);
        return INVALID_SOCKET;
    }

    s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        printf("GRESKA: socket %d\n", WSAGetLastError());
        return INVALID_SOCKET;
    }
    if (connect(s, (struct sockaddr *)&adr, sizeof(adr)) == SOCKET_ERROR) {
        printf("GRESKA: connect %s:%d (%d)\n", host, port, WSAGetLastError());
        closesocket(s);
        return INVALID_SOCKET;
    }
    iskljuciNagle(s);
    return s;
}

int postaviTimeout(SOCKET s, int opcija, int ms)
{
    DWORD t = (DWORD)ms;
    if (setsockopt(s, SOL_SOCKET, opcija, (const char *)&t, sizeof(t)) == SOCKET_ERROR) {
        printf("GRESKA: setsockopt timeout %d\n", WSAGetLastError());
        return -1;
    }
    return 0;
}

int sendAll(SOCKET s, const char *buf, int n)
{
    int poslato = 0;
    while (poslato < n) {
        int r = send(s, buf + poslato, n - poslato, 0);
        if (r <= 0)
            return -1;
        poslato += r;
    }
    return 0;
}

int recvAll(SOCKET s, char *buf, int n)
{
    int primljeno = 0;
    while (primljeno < n) {
        int r = recv(s, buf + primljeno, n - primljeno, 0);
        if (r <= 0)             /* 0 = druga strana zatvorila vezu, < 0 = greska */
            return -1;
        primljeno += r;
    }
    return 0;
}

int posaljiZahtjevPoruku(SOCKET s, int sirina, int visina)
{
    ZahtjevPoruka p;
    p.sirina = (int)htonl((u_long)sirina);
    p.visina = (int)htonl((u_long)visina);
    return sendAll(s, (const char *)&p, (int)sizeof(p));
}

int primiZahtjevPoruku(SOCKET s, int *sirina, int *visina)
{
    ZahtjevPoruka p;
    if (recvAll(s, (char *)&p, (int)sizeof(p)) != 0)
        return -1;
    *sirina = (int)ntohl((u_long)p.sirina);
    *visina = (int)ntohl((u_long)p.visina);
    return 0;
}

int posaljiRadnikPoruku(SOCKET s, MsgTip tip, int reqId, int sirina, int visina)
{
    RadnikPoruka p;
    p.tip = (char)tip;
    p.reqId = (int)htonl((u_long)reqId);
    p.sirina = (int)htonl((u_long)sirina);
    p.visina = (int)htonl((u_long)visina);
    return sendAll(s, (const char *)&p, (int)sizeof(p));
}

int primiRadnikPoruku(SOCKET s, RadnikPoruka *m)
{
    if (recvAll(s, (char *)m, (int)sizeof(*m)) != 0)
        return -1;
    m->reqId = (int)ntohl((u_long)m->reqId);
    m->sirina = (int)ntohl((u_long)m->sirina);
    m->visina = (int)ntohl((u_long)m->visina);
    return 0;
}

int dimenzijeIspravne(int sirina, int visina)
{
    return sirina >= 1 && sirina <= MAX_DIM && visina >= 1 && visina <= MAX_DIM;
}
