/*
 * TEST_SIMULADOR.C - Prueba el reloj sin esperar segundos reales.
 * La funcion simulador_procesar_segundo avanza un segundo simulado
 * y asi podemos revisar que pasa exactamente en t=2, t=30 o t=35.
 */

#include "simulador.h"

#include <assert.h>
#include <stdio.h>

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

/* Ejecutar todas las comprobaciones del modulo. */
int main(void) {
    probar_eventos(ASIGNACION_CONTIGUA);
    probar_eventos(ASIGNACION_ENLAZADA);
    probar_eventos(ASIGNACION_INDEXADA);
    probar_disco_lleno();
    probar_fragmentacion_externa();
    probar_sobrecostos_de_metadatos(ASIGNACION_ENLAZADA);
    probar_sobrecostos_de_metadatos(ASIGNACION_INDEXADA);
    puts("Pruebas de simulacion temporal superadas.");
    return 0;
}
