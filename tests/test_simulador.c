/*
 * TEST_SIMULADOR.C - Prueba eventos virtuales y una ejecucion real corta.
 * La funcion simulador_procesar_segundo avanza un segundo simulado
 * y asi podemos revisar que pasa exactamente en t=2, t=30 o t=35.
 */

#define _POSIX_C_SOURCE 200809L
#include "simulador.h"

/* Las pruebas ejecutan operaciones dentro de assert; no desactivarlas. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Crea una configuracion pequeña y repetible para cada prueba. */
static Configuracion configurar(MecanismoAsignacion mecanismo,
                                uint64_t minimo, uint64_t maximo) {
    return (Configuracion){
        .tamano_disco_mb = 2,
        .tamano_bloque_kb = 4,
        .mecanismo = mecanismo,
        .tamano_min_archivo_kb = minimo,
        .tamano_max_archivo_kb = maximo
    };
}

/* Avanza el reloj virtual y cuenta los eventos de 30 y 35 segundos. */
static void probar_eventos(MecanismoAsignacion mecanismo) {
    Disco disco = {0};
    Configuracion configuracion = configurar(mecanismo, 8, 8);
    assert(disco_inicializar(&disco, 2, 4));
    Simulador sim = {0};
    assert(simulador_inicializar(&sim, &disco, &configuracion, 1234, NULL));
    for (uint64_t segundo = 1; segundo <= 29; ++segundo) {
        assert(simulador_procesar_segundo(&sim, segundo));
    }
    assert(sim.creados == 14);
    assert(sim.eliminados == 0);
    assert(sim.accesos_realizados == 0);
    assert(sim.cantidad_activos == 14);

    assert(simulador_procesar_segundo(&sim, 30));
    assert(sim.creados == 15);
    assert(sim.eliminados == 1);
    assert(sim.accesos_realizados == 1);
    assert(sim.cantidad_activos == 14);
    assert(sim.suma_accesos >= 1);

    for (uint64_t segundo = 31; segundo <= 35; ++segundo) {
        assert(simulador_procesar_segundo(&sim, segundo));
    }
    assert(sim.creados == 17);
    assert(sim.eliminados == 2);
    assert(sim.accesos_realizados == 2);
    assert(sim.cantidad_activos == 15);
    assert(sim.creados - sim.eliminados == sim.cantidad_activos);
    assert(disco.bloques_libres < disco.cantidad_bloques);

    simulador_destruir(&sim);
    assert(disco.bloques_libres == disco.cantidad_bloques);
    disco_destruir(&disco);
}

/* Cuando se llena el disco, la simulacion debe terminar. */
static void probar_disco_lleno(void) {
    Disco disco = {0};
    Configuracion configuracion = configurar(ASIGNACION_CONTIGUA, 2048, 2048);
    assert(disco_inicializar(&disco, 2, 4));
    Simulador sim = {0};
    assert(simulador_inicializar(&sim, &disco, &configuracion, 2026, NULL));
    assert(simulador_procesar_segundo(&sim, 1));
    assert(simulador_procesar_segundo(&sim, 2));
    assert(sim.creados == 1);
    assert(disco.bloques_libres == 0);
    assert(simulador_procesar_segundo(&sim, 3));
    assert(!simulador_procesar_segundo(&sim, 4));
    assert(sim.motivo_fin == SIMULACION_SIN_ESPACIO);
    assert(sim.creados == 1);
    assert(!simulador_procesar_segundo(&sim, 5));
    simulador_destruir(&sim);
    assert(disco.bloques_libres == disco.cantidad_bloques);
    disco_destruir(&disco);
}

/* Aunque haya bloques libres, pueden estar demasiado separados. */
static void probar_fragmentacion_externa(void) {
    Disco disco = {0};
    /* 1 MB / 256 KB = 4 bloques. Libres: 0 y 2, separados. */
    assert(disco_inicializar(&disco, 1, 256));
    assert(disco_ocupar_bloque(&disco, 1));
    assert(disco_ocupar_bloque(&disco, 3));
    Configuracion configuracion = {
        .tamano_disco_mb = 1,
        .tamano_bloque_kb = 256,
        .mecanismo = ASIGNACION_CONTIGUA,
        .tamano_min_archivo_kb = 512,
        .tamano_max_archivo_kb = 512
    };
    Simulador sim = {0};
    assert(simulador_inicializar(&sim, &disco, &configuracion, 11, NULL));
    assert(simulador_procesar_segundo(&sim, 1));
    assert(!simulador_procesar_segundo(&sim, 2));
    assert(sim.motivo_fin == SIMULACION_FRAGMENTACION);
    assert(sim.creados == 0);
    assert(sim.fragmentacion_actual == 1);
    simulador_destruir(&sim);
    assert(disco_liberar_bloque(&disco, 1));
    assert(disco_liberar_bloque(&disco, 3));
    disco_destruir(&disco);
}

/* En enlazada e indexada tambien se reserva espacio de metadatos. */
static void probar_sobrecostos_de_metadatos(MecanismoAsignacion mecanismo) {
    Disco disco = {0};
    assert(disco_inicializar(&disco, 1, 256));
    Configuracion configuracion = {
        .tamano_disco_mb = 1,
        .tamano_bloque_kb = 256,
        .mecanismo = mecanismo,
        .tamano_min_archivo_kb = 1024,
        .tamano_max_archivo_kb = 1024
    };
    Simulador sim = {0};
    assert(simulador_inicializar(&sim, &disco, &configuracion, 13, NULL));
    assert(simulador_procesar_segundo(&sim, 1));
    assert(!simulador_procesar_segundo(&sim, 2));
    assert(sim.motivo_fin == SIMULACION_SIN_ESPACIO);
    assert(sim.creados == 0);
    simulador_destruir(&sim);
    assert(disco.bloques_libres == disco.cantidad_bloques);
    disco_destruir(&disco);
}

/* Las llamadas directas deben respetar las mismas reglas que el teclado. */
static void probar_configuracion_invalida(void) {
    Disco disco = {0};
    Simulador sim = {0};
    Configuracion valida = configurar(ASIGNACION_CONTIGUA, 4, 8);
    assert(disco_inicializar(&disco, 2, 4));
    Configuracion casos[] = {
        {0, 4, ASIGNACION_CONTIGUA, 4, 8},
        {DISCO_MAX_MB + 1, 4, ASIGNACION_CONTIGUA, 4, 8},
        {1, 4, ASIGNACION_CONTIGUA, 4, 8},
        {2, 0, ASIGNACION_CONTIGUA, 4, 8},
        {2, 8, ASIGNACION_CONTIGUA, 4, 8},
        {2, 4, 0, 4, 8},
        {2, 4, 4, 4, 8},
        {2, 4, ASIGNACION_CONTIGUA, 0, 8},
        {2, 4, ASIGNACION_CONTIGUA, 8, 4},
        {2, 4, ASIGNACION_CONTIGUA, 4, 2049}
    };
    assert(!simulador_inicializar(NULL, &disco, &valida, 1, NULL));
    assert(!simulador_inicializar(&sim, NULL, &valida, 1, NULL));
    assert(!simulador_inicializar(&sim, &disco, NULL, 1, NULL));
    for (size_t i = 0; i < sizeof casos / sizeof casos[0]; ++i) {
        assert(!simulador_inicializar(&sim, &disco, &casos[i], 1, NULL));
        assert(sim.disco == NULL && sim.archivos == NULL);
        assert(disco.bloques_libres == disco.cantidad_bloques);
    }
    assert(simulador_inicializar(&sim, &disco, &valida, 0, NULL));
    assert(sim.estado_aleatorio != 0);
    assert(!simulador_inicializar(&sim, &disco, &valida, 1, NULL));
    assert(!simulador_procesar_segundo(&sim, 2));
    assert(sim.motivo_fin == SIMULACION_ERROR && sim.creados == 0);
    simulador_destruir(&sim);
    disco_destruir(&disco);
}

/* Verifica el resumen y el detalle sin depender del reloj real. */
static void probar_salida(bool completa) {
    assert(setenv("SIMULADOR_BLOQUES_COMPLETOS", completa ? "1" : "0", 1) == 0);
    Disco disco = {0};
    Simulador sim = {0};
    Configuracion c = {1, 4, ASIGNACION_CONTIGUA, 1024, 1024};
    FILE *salida = tmpfile();
    assert(salida != NULL && disco_inicializar(&disco, 1, 4));
    assert(simulador_inicializar(&sim, &disco, &c, 1, salida));
    for (uint64_t t = 1; t <= 3; ++t) {
        assert(simulador_procesar_segundo(&sim, t));
    }
    assert(!simulador_procesar_segundo(&sim, 4));
    simulador_mostrar_estadisticas(&sim);
    rewind(salida);
    char texto[4096] = {0};
    assert(fread(texto, 1, sizeof texto - 1, salida) > 0);
    assert(!ferror(salida) && feof(salida));
    assert(strstr(texto, "Bloques de datos (256): [0, 1, 2") != NULL);
    assert(strstr(texto, "253, 254, 255]") != NULL);
    assert((strstr(texto, "...") == NULL) == completa);
    assert((strstr(texto, ", 100, ") != NULL) == completa);
    assert(strstr(texto, "Motivo de termino: espacio insuficiente") != NULL);
    assert(strstr(texto, "Tiempo simulado: 4 segundos") != NULL);
    assert(strstr(texto, "256 ocupados, 0 libres, 256 totales (100.00% usado)") != NULL);
    assert(strstr(texto, "Espacio: 1024 KB ocupados, 0 KB libres, 0 KB no asignables") != NULL);
    assert(strstr(texto, "Archivos creados: 1") != NULL);
    assert(strstr(texto, "Archivos eliminados: 0") != NULL);
    assert(strstr(texto, "Archivos activos: 1") != NULL);
    assert(strstr(texto, "Fragmentacion externa: 0 bloques (0 KB)") != NULL);
    assert(strstr(texto, "Mayor tramo libre: 0 bloques") != NULL);
    assert(strstr(texto, "Accesos realizados: 0") != NULL);
    assert(strstr(texto, "Total de accesos a bloques: 0") != NULL);
    assert(strstr(texto, "Promedio de accesos por consulta: 0.00 (sin consultas)") != NULL);
    simulador_destruir(&sim);
    assert(disco.bloques_libres == disco.cantidad_bloques);
    disco_destruir(&disco);
    fclose(salida);
    assert(unsetenv("SIMULADOR_BLOQUES_COMPLETOS") == 0);
}

/* La semilla fija permite verificar valores y orden sin depender del reloj. */
static void probar_traza_y_promedio(MecanismoAsignacion mecanismo) {
    Disco disco = {0};
    Simulador sim = {0};
    bool indexada = mecanismo == ASIGNACION_INDEXADA;
    Configuracion c = indexada ? (Configuracion){16, 1, mecanismo, 513, 513} :
                                 configurar(mecanismo, 8, 24);
    char *texto = NULL;
    size_t longitud = 0;
    FILE *salida = open_memstream(&texto, &longitud);
    assert(salida != NULL);
    assert(disco_inicializar(&disco, c.tamano_disco_mb, c.tamano_bloque_kb));
    assert(simulador_inicializar(&sim, &disco, &c, 1234, salida));
    for (uint64_t t = 1; t <= 40; ++t) {
        assert(simulador_procesar_segundo(&sim, t));
    }
    assert(sim.creados == 20 && sim.eliminados == 3 && sim.accesos_realizados == 3);
    assert(sim.suma_accesos == (indexada ? 7 : 4));
    simulador_mostrar_estadisticas(&sim);
    assert(fclose(salida) == 0);
    sim.salida = NULL;
    assert(texto != NULL && longitud > 0);
    /* Resultados esperados para semilla 1234, no calculados desde el estado final. */
    const char *consultas[3];
    if (indexada) {
        assert(strstr(texto, "Bloques indice (3): [0, 1, 2]") != NULL);
        consultas[0] = "[t=30s] Acceso al archivo #8   | posicion logica 118 KB -> bloque indice 3612 (1 indices recorridos) -> bloque fisico 3733 | 2 accesos";
        consultas[1] = "[t=35s] Acceso al archivo #10  | posicion logica 261 KB -> bloque indice 4645 (2 indices recorridos) -> bloque fisico 4908 | 3 accesos";
        consultas[2] = "[t=40s] Acceso al archivo #20  | posicion logica 237 KB -> bloque indice 8772 (1 indices recorridos) -> bloque fisico 9012 | 2 accesos";
        assert(strstr(texto, "Total de accesos a bloques: 7\n") != NULL);
        assert(strstr(texto, "Promedio de accesos por consulta: 2.33\n") != NULL);
    } else {
        assert(strstr(texto, "[t=2s] Creado archivo #1   | 24 KB") != NULL);
        assert(strstr(texto, "[t=4s] Creado archivo #2   | 23 KB") != NULL);
        consultas[0] = "[t=30s] Acceso al archivo #8   | posicion logica 4 KB -> bloque fisico 36 | 2 accesos";
        consultas[1] = "[t=35s] Acceso al archivo #10  | posicion logica 0 KB -> bloque fisico 44 | 1 accesos";
        consultas[2] = "[t=40s] Acceso al archivo #20  | posicion logica 3 KB -> bloque fisico 79 | 1 accesos";
        assert(strstr(texto, "Total de accesos a bloques: 4\n") != NULL);
        assert(strstr(texto, "Promedio de accesos por consulta: 1.33\n") != NULL);
    }
    const char *borrados[3] = {
        indexada ? "[t=30s] Eliminado archivo #12  | liberados 516 bloques" :
                   "[t=30s] Eliminado archivo #12  | liberados 6 bloques",
        indexada ? "[t=35s] Eliminado archivo #5   | liberados 516 bloques" :
                   "[t=35s] Eliminado archivo #5   | liberados 4 bloques",
        indexada ? "[t=40s] Eliminado archivo #14  | liberados 516 bloques" :
                   "[t=40s] Eliminado archivo #14  | liberados 6 bloques"
    };
    for (size_t i = 0; i < 3; ++i) {
        const char *acceso = strstr(texto, consultas[i]);
        const char *borrado = strstr(texto, borrados[i]);
        assert(acceso != NULL && borrado != NULL && acceso < borrado);
    }
    assert(strstr(texto, "Accesos realizados: 3\n") != NULL);
    free(texto);
    simulador_destruir(&sim);
    assert(disco.bloques_libres == disco.cantidad_bloques);
    disco_destruir(&disco);
}

/* Si caben los datos pero no los indices adicionales, debe faltar espacio. */
static void probar_limite_indice(void) {
    Disco disco = {0};
    Simulador sim = {0};
    Configuracion c = {1, 1, ASIGNACION_INDEXADA, 256, 256};
    assert(disco_inicializar(&disco, 1, 1));
    for (size_t i = 0; i < 767; ++i) {
        assert(disco_ocupar_bloque(&disco, i));
    }
    assert(simulador_inicializar(&sim, &disco, &c, 1, NULL));
    assert(simulador_procesar_segundo(&sim, 1));
    assert(!simulador_procesar_segundo(&sim, 2));
    assert(sim.motivo_fin == SIMULACION_SIN_ESPACIO);
    assert(sim.creados == 0 && disco.bloques_libres == 257);
    simulador_destruir(&sim);
    disco_destruir(&disco);
}

/* Una ejecucion corta real: el primer intento falla en el segundo dos. */
static void probar_reloj_real(void) {
    Disco disco = {0};
    Simulador sim = {0};
    Configuracion c = {1, 4, ASIGNACION_INDEXADA, 1024, 1024};
    struct timespec inicio, fin;
    assert(disco_inicializar(&disco, 1, 4));
    assert(simulador_inicializar(&sim, &disco, &c, 1, NULL));
    assert(clock_gettime(CLOCK_MONOTONIC, &inicio) == 0);
    assert(simulador_ejecutar(&sim));
    assert(clock_gettime(CLOCK_MONOTONIC, &fin) == 0);
    double segundos = (double)(fin.tv_sec - inicio.tv_sec) +
                      (double)(fin.tv_nsec - inicio.tv_nsec) / 1e9;
    assert(sim.ultimo_segundo == 2 && sim.motivo_fin == SIMULACION_SIN_ESPACIO);
    /* Margen para el planificador; no se exige tiempo real duro. */
    assert(segundos >= 1.9 && segundos < 3.9);
    simulador_destruir(&sim);
    disco_destruir(&disco);
}

/* Ejecutar todas las comprobaciones del modulo. */
int main(void) {
    probar_eventos(ASIGNACION_CONTIGUA);
    probar_eventos(ASIGNACION_ENLAZADA);
    probar_eventos(ASIGNACION_INDEXADA);
    probar_disco_lleno();
    probar_configuracion_invalida();
    probar_salida(false);
    probar_salida(true);
    probar_fragmentacion_externa();
    probar_sobrecostos_de_metadatos(ASIGNACION_ENLAZADA);
    probar_sobrecostos_de_metadatos(ASIGNACION_INDEXADA);
    probar_traza_y_promedio(ASIGNACION_ENLAZADA);
    probar_traza_y_promedio(ASIGNACION_INDEXADA);
    probar_limite_indice();
    probar_reloj_real();
    puts("Pruebas de simulacion temporal superadas.");
    return 0;
}
