/* TEST_CONFIGURACION.C - Pruebas de la entrada real, sin intervencion manual. */
#define _POSIX_C_SOURCE 200809L
#include "configuracion.h"
#include "disco.h"

/* Las pruebas ejecutan operaciones dentro de assert; no desactivarlas. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Redirigir stdin y stdout solo durante una llamada a configuracion_leer. */
static bool ejecutar_entrada(const char *entrada, size_t longitud,
                             Configuracion *configuracion) {
    FILE *datos = tmpfile();
    FILE *salida = tmpfile();
    assert(datos != NULL && salida != NULL);
    assert(fwrite(entrada, 1, longitud, datos) == longitud);
    rewind(datos);
    int anterior_entrada = dup(STDIN_FILENO);
    int anterior_salida = dup(STDOUT_FILENO);
    assert(anterior_entrada >= 0 && anterior_salida >= 0);
    assert(fflush(stdout) == 0);
    assert(dup2(fileno(datos), STDIN_FILENO) >= 0);
    assert(dup2(fileno(salida), STDOUT_FILENO) >= 0);
    clearerr(stdin);
    bool resultado = configuracion_leer(configuracion);
    assert(fflush(stdout) == 0);
    assert(dup2(anterior_entrada, STDIN_FILENO) >= 0);
    assert(dup2(anterior_salida, STDOUT_FILENO) >= 0);
    clearerr(stdin);
    assert(close(anterior_entrada) == 0);
    assert(close(anterior_salida) == 0);
    assert(fclose(datos) == 0);
    assert(fclose(salida) == 0);
    return resultado;
}

static void comprobar(const Configuracion *c, uint64_t mb, uint64_t kb,
                      MecanismoAsignacion mecanismo, uint64_t min, uint64_t max) {
    assert(c->tamano_disco_mb == mb && c->tamano_bloque_kb == kb);
    assert(c->mecanismo == mecanismo);
    assert(c->tamano_min_archivo_kb == min && c->tamano_max_archivo_kb == max);
}

int main(void) {
    /* Evita que stdin conserve datos de una redireccion anterior. */
    assert(setvbuf(stdin, NULL, _IONBF, 0) == 0);
    Configuracion c = {0};
    assert(!configuracion_leer(NULL));
    const char valida[] = " 1 \n4\n3\n8\n32"; /* EOF sin salto final. */
    assert(ejecutar_entrada(valida, sizeof valida - 1, &c));
    comprobar(&c, 1, 4, ASIGNACION_INDEXADA, 8, 32);

    const char invalida[] = "texto\n0\n-1\n1.5\n1x\n18446744073709551616\n"
                            "2\n2049\n0\n4\n0\n4\n2\n0\n2049\n8\n7\n2049\n32\n";
    assert(ejecutar_entrada(invalida, sizeof invalida - 1, &c));
    comprobar(&c, 2, 4, ASIGNACION_ENLAZADA, 8, 32);

    char larga[256];
    memset(larga, '9', 200);
    strcpy(larga + 200, "\n1\n4\n1\n4\n4\n");
    assert(ejecutar_entrada(larga, strlen(larga), &c));
    comprobar(&c, 1, 4, ASIGNACION_CONTIGUA, 4, 4);

    const char nul[] = "9\0basura\n1\n4\n1\n4\n4\n";
    assert(ejecutar_entrada(nul, sizeof nul - 1, &c));
    comprobar(&c, 1, 4, ASIGNACION_CONTIGUA, 4, 4);

    /* El limite se prueba sin reservar un disco gigantesco. */
    char limite[256];
    int n = snprintf(limite, sizeof limite, "%" PRIu64 "\n%" PRIu64 "\n%" PRIu64 "\n3\n1\n1\n",
                     DISCO_MAX_MB + 1, DISCO_MAX_MB, DISCO_MAX_MB * UINT64_C(1024));
    assert(n > 0 && (size_t)n < sizeof limite);
    assert(ejecutar_entrada(limite, (size_t)n, &c));
    comprobar(&c, DISCO_MAX_MB, DISCO_MAX_MB * UINT64_C(1024), ASIGNACION_INDEXADA, 1, 1);

    const char direcciones[] = "4194304\n1\n2\n2\n1\n1\n";
    assert(ejecutar_entrada(direcciones, sizeof direcciones - 1, &c));
    comprobar(&c, UINT64_C(4194304), 2, ASIGNACION_ENLAZADA, 1, 1);

    const char *incompletas[] = {"", "1\n", "1\n4\n", "1\n4\n1\n", "1\n4\n1\n4\n"};
    for (size_t i = 0; i < sizeof incompletas / sizeof incompletas[0]; ++i) {
        assert(!ejecutar_entrada(incompletas[i], strlen(incompletas[i]), &c));
        comprobar(&c, UINT64_C(4194304), 2, ASIGNACION_ENLAZADA, 1, 1);
    }
    puts("Pruebas de configuracion superadas.");
    return 0;
}
