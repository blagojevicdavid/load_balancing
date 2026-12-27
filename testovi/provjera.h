/* provjera.h - minimalna pomoc za jedinicne testove. */
#ifndef PROVJERA_H
#define PROVJERA_H
#include <stdio.h>
#include <crtdbg.h>

static int gProvjera = 0;
static int gNeuspjeha = 0;

#define PROVJERI(uslov) \
    do { \
        gProvjera++; \
        if (!(uslov)) { \
            gNeuspjeha++; \
            printf("  PAD: %s:%d  %s\n", __FILE__, __LINE__, #uslov); \
        } \
    } while (__LINE__ == -1)

static int zavrsiTest(const char *ime)
{
#ifdef _DEBUG
    PROVJERI(_CrtDumpMemoryLeaks() == 0);
#endif
    printf("%s: %d provjera, %d neuspjesnih -> %s\n", ime, gProvjera, gNeuspjeha,
           gNeuspjeha == 0 ? "OK" : "PAD");
    return gNeuspjeha == 0 ? 0 : 1;
}
#endif
