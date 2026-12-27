/* test_bafer.c - redoslijed, prazan i pun bafer, vise proizvodjaca, zatvaranje. */
#include "../common/kruzni_bafer.h"
#include "provjera.h"

#define KAPACITET 10
#define ELEMENATA 100000

static KruzniBafer gQ;
static volatile LONG gPushRezultat;

static DWORD WINAPI proizvodjac(LPVOID param)
{
    int n = *(int *)param, i;
    Zahtjev z = { NULL, 0, 1, 1, 0 };
    for (i = 1; i <= n; i++) {
        z.reqId = i;
        kb_push(&gQ, &z);
    }
    return 0;
}

static DWORD WINAPI jedanPush(LPVOID param)
{
    Zahtjev z = { NULL, 999, 1, 1, 0 };
    (void)param;
    InterlockedExchange(&gPushRezultat, kb_push(&gQ, &z));
    return 0;
}

static void testRedoslijed(void)
{
    int n = ELEMENATA, i, redom = 1;
    Zahtjev z;
    HANDLE h;
    PROVJERI(kb_init(&gQ, KAPACITET, 2) == 0);
    h = CreateThread(NULL, 0, proizvodjac, &n, 0, NULL);
    PROVJERI(h != NULL);
    if (h == NULL) return;
    for (i = 1; i <= n; i++) {
        kb_pop(&gQ, &z);
        if (z.reqId != i) redom = 0;
    }
    WaitForSingleObject(h, INFINITE);
    CloseHandle(h);
    PROVJERI(redom);
    PROVJERI(kb_count(&gQ) == 0);
    kb_unisti(&gQ);
}

/* Zadatak sa vjezbi 2: dva proizvodjaca po 10.000, zbir mora biti 100.010.000. */
static void testDvaProizvodjaca(void)
{
    int n = 10000, i;
    long zbir = 0;
    Zahtjev z;
    HANDLE h[2];
    PROVJERI(kb_init(&gQ, KAPACITET, 2) == 0);
    h[0] = CreateThread(NULL, 0, proizvodjac, &n, 0, NULL);
    h[1] = CreateThread(NULL, 0, proizvodjac, &n, 0, NULL);
    PROVJERI(h[0] != NULL && h[1] != NULL);
    if (h[0] == NULL || h[1] == NULL) return;
    for (i = 0; i < 2 * n; i++) {
        kb_pop(&gQ, &z);
        zbir += z.reqId;
    }
    WaitForMultipleObjects(2, h, TRUE, INFINITE);
    CloseHandle(h[0]);
    CloseHandle(h[1]);
    PROVJERI(zbir == 100010000L);
    PROVJERI(kb_count(&gQ) == 0);
    kb_unisti(&gQ);
}

static void testPrazanPun(void)
{
    int i;
    Zahtjev z = { NULL, 0, 1, 1, 0 };
    HANDLE h;
    PROVJERI(kb_init(&gQ, KAPACITET, 2) == 0);
    PROVJERI(WaitForSingleObject(gQ.semPodaci, 0) == WAIT_TIMEOUT);     /* prazan: citalac ceka */
    for (i = 1; i <= KAPACITET; i++) {
        z.reqId = i;
        PROVJERI(kb_push(&gQ, &z) == 0);
    }
    PROVJERI(kb_count(&gQ) == KAPACITET);

    gPushRezultat = 77;
    h = CreateThread(NULL, 0, jedanPush, NULL, 0, NULL);
    PROVJERI(h != NULL);
    if (h == NULL) return;
    PROVJERI(WaitForSingleObject(h, 200) == WAIT_TIMEOUT);              /* pun: pisac ceka */
    kb_pop(&gQ, &z);
    PROVJERI(z.reqId == 1);
    PROVJERI(WaitForSingleObject(h, 2000) == WAIT_OBJECT_0);            /* oslobodjeno mjesto */
    CloseHandle(h);
    PROVJERI(gPushRezultat == 0);
    PROVJERI(kb_count(&gQ) == KAPACITET);
    for (i = 2; i <= KAPACITET; i++) {
        kb_pop(&gQ, &z);
        PROVJERI(z.reqId == i);
    }
    kb_pop(&gQ, &z);
    PROVJERI(z.reqId == 999);
    PROVJERI(kb_count(&gQ) == 0);
    kb_unisti(&gQ);
}

/* Gasenje: niti koje cekaju u kb_push na punom baferu moraju se probuditi. */
static void testZatvaranje(void)
{
    int i;
    Zahtjev z = { NULL, 1, 1, 1, 0 };
    HANDLE h[3];
    PROVJERI(kb_init(&gQ, KAPACITET, 2) == 0);
    for (i = 0; i < KAPACITET; i++)
        kb_push(&gQ, &z);
    for (i = 0; i < 3; i++) {
        h[i] = CreateThread(NULL, 0, jedanPush, NULL, 0, NULL);
        PROVJERI(h[i] != NULL);
        if (h[i] == NULL) return;
    }
    Sleep(100);
    kb_zatvori(&gQ);
    PROVJERI(WaitForMultipleObjects(3, h, TRUE, 2000) == WAIT_OBJECT_0);
    PROVJERI(gPushRezultat == -1);
    PROVJERI(kb_count(&gQ) == KAPACITET);
    for (i = 0; i < 3; i++)
        CloseHandle(h[i]);
    kb_unisti(&gQ);
}

/* Vraceni zahtjevi idu na pocetak, i kad je red pun, i ne oslobadjaju tudja mjesta. */
static void testVracanje(void)
{
    int i;
    Zahtjev z = { NULL, 0, 1, 1, 0 };
    PROVJERI(kb_init(&gQ, KAPACITET, 2) == 0);
    for (i = 1; i <= KAPACITET; i++) {
        z.reqId = i;
        kb_push(&gQ, &z);
    }
    z.reqId = 101;
    kb_vrati(&gQ, &z);
    z.reqId = 102;
    kb_vrati(&gQ, &z);
    PROVJERI(kb_count(&gQ) == KAPACITET + 2);
    kb_pop(&gQ, &z);
    PROVJERI(z.reqId == 102);
    kb_pop(&gQ, &z);
    PROVJERI(z.reqId == 101);
    PROVJERI(WaitForSingleObject(gQ.semMjesta, 0) == WAIT_TIMEOUT);     /* i dalje pun */
    for (i = 1; i <= KAPACITET; i++) {
        kb_pop(&gQ, &z);
        PROVJERI(z.reqId == i);
    }
    PROVJERI(kb_count(&gQ) == 0);
    for (i = 0; i < KAPACITET; i++)     /* tacno KAPACITET slobodnih mjesta */
        PROVJERI(WaitForSingleObject(gQ.semMjesta, 0) == WAIT_OBJECT_0);
    PROVJERI(WaitForSingleObject(gQ.semMjesta, 0) == WAIT_TIMEOUT);
    kb_unisti(&gQ);
}

int main(void)
{
    testRedoslijed();
    testDvaProizvodjaca();
    testPrazanPun();
    testZatvaranje();
    testVracanje();
    return zavrsiTest("test_bafer");
}
