/* kruzni_bafer.c - thread-safe kruzni bafer (proizvodjac/potrosac sa vjezbi 2). */
#include "kruzni_bafer.h"
#include <stdlib.h>

int kb_init(KruzniBafer *q, int kapacitet, int rezerva)
{
    q->velicina = kapacitet + rezerva;
    q->niz = (Zahtjev *)malloc((size_t)q->velicina * sizeof(Zahtjev));
    q->semMjesta = CreateSemaphore(NULL, kapacitet, kapacitet, NULL);
    q->semPodaci = CreateSemaphore(NULL, 0, q->velicina, NULL);
    if (q->niz == NULL || q->semMjesta == NULL || q->semPodaci == NULL) {
        free(q->niz);
        if (q->semMjesta != NULL) CloseHandle(q->semMjesta);
        if (q->semPodaci != NULL) CloseHandle(q->semPodaci);
        return -1;
    }
    q->kapacitet = kapacitet;
    q->head = q->tail = q->count = 0;
    q->vraceni = 0;
    q->zatvoren = 0;
    InitializeCriticalSection(&q->cs);
    return 0;
}

void kb_unisti(KruzniBafer *q)
{
    CloseHandle(q->semMjesta);
    CloseHandle(q->semPodaci);
    DeleteCriticalSection(&q->cs);
    free(q->niz);
    q->niz = NULL;
}

int kb_push(KruzniBafer *q, const Zahtjev *z)
{
    WaitForSingleObject(q->semMjesta, INFINITE);
    if (q->zatvoren) {
        ReleaseSemaphore(q->semMjesta, 1, NULL);    /* probudi i sljedeceg koji ceka */
        return -1;
    }
    EnterCriticalSection(&q->cs);
    q->niz[q->tail] = *z;
    q->tail = (q->tail + 1) % q->velicina;
    q->count++;
    LeaveCriticalSection(&q->cs);
    ReleaseSemaphore(q->semPodaci, 1, NULL);
    return 0;
}

void kb_uzmi(KruzniBafer *q, Zahtjev *z)
{
    int zauzimaMjesto;

    EnterCriticalSection(&q->cs);
    *z = q->niz[q->head];
    q->head = (q->head + 1) % q->velicina;
    q->count--;
    /* Vraceni zahtjevi su uvijek prvi u redu i ne trose mjesta iz semMjesta. */
    zauzimaMjesto = q->vraceni == 0;
    if (!zauzimaMjesto)
        q->vraceni--;
    LeaveCriticalSection(&q->cs);
    if (zauzimaMjesto)
        ReleaseSemaphore(q->semMjesta, 1, NULL);
}

/* Koristi rezervu, pa ne ceka ni kad je red pun. Pozivalac garantuje da istovremeno
   vracenih nema vise od rezerve (LB: najvise jedan po radniku). */
void kb_vrati(KruzniBafer *q, const Zahtjev *z)
{
    EnterCriticalSection(&q->cs);
    q->head = (q->head + q->velicina - 1) % q->velicina;
    q->niz[q->head] = *z;
    q->count++;
    q->vraceni++;
    LeaveCriticalSection(&q->cs);
    ReleaseSemaphore(q->semPodaci, 1, NULL);
}

void kb_pop(KruzniBafer *q, Zahtjev *z)
{
    WaitForSingleObject(q->semPodaci, INFINITE);
    kb_uzmi(q, z);
}

int kb_count(KruzniBafer *q)
{
    int c;
    EnterCriticalSection(&q->cs);
    c = q->count;
    LeaveCriticalSection(&q->cs);
    return c;
}

void kb_zatvori(KruzniBafer *q)
{
    InterlockedExchange(&q->zatvoren, 1);
    /* Ako neko ceka, brojac je 0 i ovo ga budi. Ako je brojac vec pun, niko ne ceka,
       a neuspjeh ReleaseSemaphore se namjerno ignorise. */
    ReleaseSemaphore(q->semMjesta, 1, NULL);
}
