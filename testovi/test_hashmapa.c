/* test_hashmapa.c - put, get, remove, kolizije, prazna mapa, vise niti. */
#include "../common/hashmapa.h"
#include "provjera.h"

#define PO_NITI 5000

static HashMapa gMapa;

static void testPrazna(void)
{
    HashMapa m;
    SOCKET k[4];
    PROVJERI(hm_init(&m, BROJ_KANTI) == 0);
    PROVJERI(m.broj == 0);
    PROVJERI(hm_get(&m, 5) == NULL);
    PROVJERI(hm_remove(&m, 5) == NULL);
    PROVJERI(hm_kopirajKljuceve(&m, k, 4) == 0);
    hm_unisti(&m);
}

static void testOsnovno(void)
{
    HashMapa m;
    int a = 1, b = 2;
    PROVJERI(hm_init(&m, BROJ_KANTI) == 0);
    PROVJERI(hm_put(&m, 100, &a) == 0);
    PROVJERI(hm_get(&m, 100) == &a);
    PROVJERI(hm_put(&m, 100, &b) == 0);         /* isti kljuc: zamjena, ne novi cvor */
    PROVJERI(hm_get(&m, 100) == &b);
    PROVJERI(m.broj == 1);
    PROVJERI(hm_remove(&m, 100) == &b);
    PROVJERI(hm_get(&m, 100) == NULL);
    PROVJERI(m.broj == 0);
    hm_unisti(&m);
}

/* 17, 25, 33 i 41 daju istu kantu za velicinu 8 (primjer sa vjezbi 1). */
static void testKolizije(void)
{
    HashMapa m;
    int v[4];
    SOCKET k[8];
    PROVJERI(hm_init(&m, 8) == 0);
    hm_put(&m, 17, &v[0]);
    hm_put(&m, 25, &v[1]);
    hm_put(&m, 33, &v[2]);
    hm_put(&m, 41, &v[3]);
    PROVJERI(m.broj == 4);
    PROVJERI(hm_get(&m, 17) == &v[0]);
    PROVJERI(hm_get(&m, 41) == &v[3]);
    PROVJERI(hm_get(&m, 49) == NULL);           /* ista kanta, a kljuca nema */
    PROVJERI(hm_remove(&m, 25) == &v[1]);       /* iz sredine liste */
    PROVJERI(hm_get(&m, 17) == &v[0]);
    PROVJERI(hm_get(&m, 33) == &v[2]);
    PROVJERI(hm_remove(&m, 41) == &v[3]);       /* glava liste */
    PROVJERI(hm_remove(&m, 17) == &v[0]);       /* kraj liste */
    PROVJERI(hm_get(&m, 33) == &v[2]);
    PROVJERI(hm_kopirajKljuceve(&m, k, 8) == 1 && k[0] == 33);
    hm_put(&m, 1, &v[0]);
    PROVJERI(hm_kopirajKljuceve(&m, k, 1) == 1); /* postuje max */
    hm_unisti(&m);                               /* oslobadja i preostale cvorove */
}

static DWORD WINAPI nitUpis(LPVOID param)
{
    int pocetak = *(int *)param, i;
    for (i = 0; i < PO_NITI; i++)
        hm_put(&gMapa, (SOCKET)(pocetak + i), &gMapa);
    for (i = 0; i < PO_NITI; i += 2)
        hm_remove(&gMapa, (SOCKET)(pocetak + i));
    return 0;
}

static void testViseNiti(void)
{
    HANDLE h[4];
    int pocetak[4], i, n = 0;
    PROVJERI(hm_init(&gMapa, BROJ_KANTI) == 0);
    for (i = 0; i < 4; i++) {
        pocetak[i] = i * PO_NITI;
        h[i] = CreateThread(NULL, 0, nitUpis, &pocetak[i], 0, NULL);
        PROVJERI(h[i] != NULL);
        if (h[i] != NULL) n++;
    }
    if (n == 4)
        WaitForMultipleObjects(4, h, TRUE, INFINITE);
    for (i = 0; i < 4; i++)
        if (h[i] != NULL) CloseHandle(h[i]);
    PROVJERI(gMapa.broj == 4 * PO_NITI / 2);
    PROVJERI(hm_get(&gMapa, 0) == NULL);
    PROVJERI(hm_get(&gMapa, 1) == &gMapa);
    hm_unisti(&gMapa);
}

int main(void)
{
    testPrazna();
    testOsnovno();
    testKolizije();
    testViseNiti();
    return zavrsiTest("test_hashmapa");
}
