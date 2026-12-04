/*
 * TEST_INTEGRACION.C - Ultima comprobacion: todos los modulos juntos.
 * Creamos, consultamos y borramos archivos de los tres tipos.
 * Despues de cada evento revisamos que ninguna casilla este duplicada.
 * Todo usa segundos virtuales para no esperar en tiempo real.
 */

#include "simulador.h"

#include "contigua.h"
#include "enlazada.h"
#include "indexada.h"

/* Las pruebas ejecutan operaciones dentro de assert; no desactivarlas. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Division entera hacia arriba, sin desbordar sumando el divisor. */
static uint64_t techo(uint64_t a, uint64_t b) {
    assert(b > 0);
    return a / b + (a % b != 0);
}

/* Marcar cada casilla una sola vez: si se repite, dos archivos la comparten. */
static void marcar_bloque(const Disco *disco, bool *vistos,
                          size_t bloque, size_t *total) {
    assert(bloque < disco->cantidad_bloques);
    assert(disco->ocupados[bloque]);
    assert(!vistos[bloque]); /* Ningun bloque pertenece a dos archivos. */
    vistos[bloque] = true;
    ++*total;
}

/* Comparar la direccion y costo calculados con lo guardado en el archivo. */
static void verificar_acceso(const Simulador *sim, const Archivo *archivo,
                            uint64_t posicion_kb) {
    size_t fisico = SIZE_MAX;
    size_t accesos = 0;
    bool resultado = false;
    size_t indice_dato = 0;
    uint64_t bloque_kb = sim->disco->tamano_bloque_kb;

    switch (sim->configuracion.mecanismo) {
        case ASIGNACION_CONTIGUA:
            indice_dato = (size_t)(posicion_kb / bloque_kb);
            resultado = contigua_acceder(sim->disco, archivo, posicion_kb,
                                          &fisico, &accesos);
            assert(accesos == 1);
            break;
        case ASIGNACION_ENLAZADA: {
            uint64_t bytes_utiles = bloque_kb * 1024 - ENLAZADA_BYTES_PUNTERO;
            indice_dato = (size_t)(posicion_kb * 1024 / bytes_utiles);
            resultado = enlazada_acceder(sim->disco, archivo, posicion_kb,
                                          &fisico, &accesos);
            assert(accesos == indice_dato + 1);
            break;
        }
        case ASIGNACION_INDEXADA:
            indice_dato = (size_t)(posicion_kb / bloque_kb);
            resultado = indexada_acceder(sim->disco, archivo, posicion_kb,
                                          &fisico, &accesos);
            assert(accesos == indice_dato / (bloque_kb * 256 - 1) + 2);
            break;
    }
    assert(resultado);
    assert(indice_dato < archivo->cantidad_bloques_datos);
    assert(fisico == archivo->bloques_datos[indice_dato]);
}

/* Se revisan invariantes despues de CADA segundo virtual, sin dormir. */
/* Revisar el disco y TODOS los archivos, no solo el ultimo que se creo. */
static void verificar_estado(const Simulador *sim) {
    const Disco *disco = sim->disco;
    bool *vistos = calloc(disco->cantidad_bloques, sizeof(*vistos));
    assert(vistos != NULL);
    size_t ocupados = 0;
    uint64_t bloque_kb = disco->tamano_bloque_kb;

    assert(sim->creados >= sim->eliminados);
    assert(sim->creados - sim->eliminados == sim->cantidad_activos);
    for (size_t i = 0; i < sim->cantidad_activos; ++i) {
        const Archivo *archivo = &sim->archivos[i];
        assert(archivo->id > 0);
        assert(archivo->tamano_kb >= sim->configuracion.tamano_min_archivo_kb);
        assert(archivo->tamano_kb <= sim->configuracion.tamano_max_archivo_kb);
        assert(archivo->cantidad_bloques_datos > 0);
        assert(archivo->bloques_datos != NULL);
        for (size_t j = 0; j < i; ++j) {
            assert(sim->archivos[j].id != archivo->id);
        }

        uint64_t datos_esperados = 0;
        uint64_t indices_esperados = 0;
        if (sim->configuracion.mecanismo == ASIGNACION_ENLAZADA) {
            uint64_t capacidad_util = bloque_kb * 1024 - ENLAZADA_BYTES_PUNTERO;
            datos_esperados = techo(archivo->tamano_kb * 1024, capacidad_util);
        } else {
            datos_esperados = techo(archivo->tamano_kb, bloque_kb);
            if (sim->configuracion.mecanismo == ASIGNACION_INDEXADA) {
                indices_esperados = techo(datos_esperados,
                                          bloque_kb * 256 - 1);
            }
        }
        assert(archivo->cantidad_bloques_datos == datos_esperados);
        assert(archivo->cantidad_bloques_indice == indices_esperados);

        for (size_t j = 0; j < archivo->cantidad_bloques_indice; ++j) {
            marcar_bloque(disco, vistos, archivo->bloques_indice[j], &ocupados);
        }
        for (size_t j = 0; j < archivo->cantidad_bloques_datos; ++j) {
            marcar_bloque(disco, vistos, archivo->bloques_datos[j], &ocupados);
            if (sim->configuracion.mecanismo == ASIGNACION_CONTIGUA && j > 0) {
                assert(archivo->bloques_datos[j] == archivo->bloques_datos[j - 1] + 1);
            }
        }
        verificar_acceso(sim, archivo, 0);
        verificar_acceso(sim, archivo, archivo->tamano_kb / 2);
        verificar_acceso(sim, archivo, archivo->tamano_kb - 1);
    }

    assert(ocupados + disco->bloques_libres == disco->cantidad_bloques);
    for (size_t i = 0; i < disco->cantidad_bloques; ++i) {
        assert(vistos[i] == disco->ocupados[i]);
    }
    assert(sim->fragmentacion_actual ==
           contigua_fragmentacion_externa_bloques(disco));
    free(vistos);
}

/* Guardar la salida en un archivo temporal y comprobar sus etiquetas. */
static void verificar_estadisticas(const Simulador *sim) {
    FILE *salida = tmpfile();
    assert(salida != NULL);
    Simulador vista = *sim;
    vista.salida = salida;
    simulador_mostrar_estadisticas(&vista);
    rewind(salida);
    char texto[2048] = {0};
    size_t leidos = fread(texto, 1, sizeof(texto) - 1, salida);
    assert(leidos > 0);
    assert(strstr(texto, "ESTADISTICAS FINALES") != NULL);
    assert(strstr(texto, "Archivos creados:") != NULL);
    assert(strstr(texto, "Archivos eliminados:") != NULL);
    assert(strstr(texto, "Fragmentacion externa:") != NULL);
    assert(strstr(texto, "Promedio de accesos por consulta:") != NULL);
    fclose(salida);
}

/* Simular hasta llenarse o fragmentarse, despues liberar todo el disco. */
static void probar_ciclo_completo(MecanismoAsignacion mecanismo, uint64_t semilla,
                                  bool indices_multiples) {
    Disco disco = {0};
    Configuracion configuracion = {
        .tamano_disco_mb = indices_multiples ? 16 : 1,
        .tamano_bloque_kb = indices_multiples ? 1 : 4,
        .mecanismo = mecanismo,
        .tamano_min_archivo_kb = indices_multiples ? 300 : 4,
        .tamano_max_archivo_kb = indices_multiples ? 650 : 24
    };
    assert(disco_inicializar(&disco, configuracion.tamano_disco_mb,
                             configuracion.tamano_bloque_kb));
    Simulador sim = {0};
    assert(simulador_inicializar(&sim, &disco, &configuracion, semilla, NULL));

    bool terminado = false;
    for (uint64_t segundo = 1; segundo <= 2000; ++segundo) {
        bool continuar = simulador_procesar_segundo(&sim, segundo);
        verificar_estado(&sim);
        if (!continuar) {
            terminado = true;
            break;
        }
    }
    assert(terminado);
    assert(sim.motivo_fin == SIMULACION_SIN_ESPACIO ||
           (mecanismo == ASIGNACION_CONTIGUA &&
            sim.motivo_fin == SIMULACION_FRAGMENTACION));
    assert(sim.ultimo_segundo >= 30);
    assert(sim.creados > 0);
    assert(sim.eliminados > 0);
    assert(sim.accesos_realizados > 0);
    assert(sim.suma_accesos >= sim.accesos_realizados);
    verificar_estadisticas(&sim);

    simulador_destruir(&sim);
    assert(disco.bloques_libres == disco.cantidad_bloques);
    disco_destruir(&disco);
}

/* Repetir las pruebas con cinco secuencias aleatorias fijas por mecanismo. */
int main(void) {
    for (uint64_t semilla = 1; semilla <= 5; ++semilla) {
        probar_ciclo_completo(ASIGNACION_CONTIGUA, semilla, false);
        probar_ciclo_completo(ASIGNACION_ENLAZADA, semilla, false);
        probar_ciclo_completo(ASIGNACION_INDEXADA, semilla, false);
        probar_ciclo_completo(ASIGNACION_INDEXADA, semilla, true);
    }
    puts("Pruebas de integracion de los tres mecanismos superadas.");
    return 0;
}
