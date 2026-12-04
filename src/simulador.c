/*
 * SIMULADOR.C - El "director" que coordina el programa.
 * Cada segundo decide si toca crear, consultar o borrar un archivo.
 * No asigna bloques por su cuenta: llama al mecanismo elegido.
 *
 * Para seguir el recorrido del codigo, lea en este orden:
 * simulador_procesar_segundo -> crear_archivo/acceder_archivo/eliminar_archivo
 * -> crear_segun_mecanismo/acceder_segun_mecanismo/eliminar_segun_mecanismo.
 */

#define _POSIX_C_SOURCE 200809L
#include "simulador.h"

#include "contigua.h"
#include "enlazada.h"
#include "indexada.h"

#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define KB_POR_MB UINT64_C(1024)

/* Generador simple con estado propio: facilita reproducir las pruebas. */
static uint64_t siguiente_aleatorio(Simulador *simulador) {
    uint64_t x = simulador->estado_aleatorio;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    simulador->estado_aleatorio = x;
    return x * UINT64_C(2685821657736338717);
}

/* Elegir un tamaño o posicion dentro del rango dado, incluidos los extremos. */
static uint64_t entero_aleatorio(Simulador *simulador, uint64_t minimo,
                                 uint64_t maximo) {
    return minimo + siguiente_aleatorio(simulador) % (maximo - minimo + 1);
}

/* La opcion elegida determina a que modulo pedirle que reserve bloques. */
static bool crear_segun_mecanismo(Simulador *sim, Archivo *archivo,
                                  uint64_t id, uint64_t tamano) {
    switch (sim->configuracion.mecanismo) {
        case ASIGNACION_CONTIGUA:
            return contigua_crear(sim->disco, archivo, id, tamano);
        case ASIGNACION_ENLAZADA:
            return enlazada_crear(sim->disco, archivo, id, tamano);
        case ASIGNACION_INDEXADA:
            return indexada_crear(sim->disco, archivo, id, tamano);
    }
    return false;
}

/* Borrar siempre con el mismo metodo con el que se creo el archivo. */
static bool eliminar_segun_mecanismo(Simulador *sim, Archivo *archivo) {
    switch (sim->configuracion.mecanismo) {
        case ASIGNACION_CONTIGUA:
            return contigua_eliminar(sim->disco, archivo);
        case ASIGNACION_ENLAZADA:
            return enlazada_eliminar(sim->disco, archivo);
        case ASIGNACION_INDEXADA:
            return indexada_eliminar(sim->disco, archivo);
    }
    return false;
}

/* Cada algoritmo sabe calcular su bloque fisico y su costo de acceso. */
static bool acceder_segun_mecanismo(Simulador *sim, const Archivo *archivo,
                                    uint64_t posicion_kb, size_t *fisico,
                                    size_t *accesos, size_t *bloque_indice) {
    switch (sim->configuracion.mecanismo) {
        case ASIGNACION_CONTIGUA:
            return contigua_acceder(sim->disco, archivo, posicion_kb, fisico, accesos);
        case ASIGNACION_ENLAZADA:
            return enlazada_acceder(sim->disco, archivo, posicion_kb, fisico, accesos);
        case ASIGNACION_INDEXADA:
            return indexada_acceder_detalle(sim->disco, archivo, posicion_kb,
                                          fisico, accesos, bloque_indice);
    }
    return false;
}

/* Anotar el espacio libre que esta fuera del tramo libre mas largo. */
static void registrar_fragmentacion(Simulador *sim) {
    sim->fragmentacion_actual = contigua_fragmentacion_externa_bloques(sim->disco);
}

/* Resumir listas largas; la lista completa sigue guardada en el archivo. */
static void mostrar_bloques(FILE *salida, const char *nombre,
                            const size_t *bloques, size_t cantidad) {
    const size_t extremo = 10;
    const char *detalle = getenv("SIMULADOR_BLOQUES_COMPLETOS");
    bool completa = detalle != NULL && strcmp(detalle, "1") == 0;

    fprintf(salida, "    %s (%zu): [", nombre, cantidad);
    for (size_t i = 0; i < cantidad; ++i) {
        if (!completa && cantidad > 2 * extremo && i == extremo) {
            fputs(", ...", salida);
            i = cantidad - extremo;
        }
        fprintf(salida, "%s%zu", i ? ", " : "", bloques[i]);
    }
    fputs("]\n", salida);
}

/* Distingue el motivo de un fallo segun la capacidad efectiva del metodo. */
/* Si falla crear un archivo, explicar por que: espacio o fragmentacion. */
static MotivoFin clasificar_fallo(const Simulador *sim, uint64_t tamano_kb) {
    uint64_t bloque_kb = sim->disco->tamano_bloque_kb;
    size_t libres = sim->disco->bloques_libres;
    uint64_t datos = tamano_kb / bloque_kb + (tamano_kb % bloque_kb != 0);
    /* En contigua no basta con tener espacio: debe estar todo junto. */
    if (sim->configuracion.mecanismo == ASIGNACION_CONTIGUA) {
        if (datos > libres) {
            return SIMULACION_SIN_ESPACIO;
        }
        size_t seguidos = 0;
        for (size_t i = 0; i < sim->disco->cantidad_bloques; ++i) {
            if (disco_bloque_libre(sim->disco, i)) {
                ++seguidos;
                if (seguidos >= datos) {
                    return SIMULACION_ERROR; /* Espacio disponible: fallo interno. */
                }
            } else {
                seguidos = 0;
            }
        }
        return SIMULACION_FRAGMENTACION;
    }
    if (sim->configuracion.mecanismo == ASIGNACION_INDEXADA) {
        uint64_t por_indice = indexada_capacidad_datos(sim->disco);
        if (por_indice == 0) {
            return SIMULACION_ERROR;
        }
        uint64_t indices = datos / por_indice + (datos % por_indice != 0);
        return datos > libres || indices > libres - datos ?
               SIMULACION_SIN_ESPACIO : SIMULACION_ERROR;
    }
    if (sim->configuracion.mecanismo == ASIGNACION_ENLAZADA) {
        if (bloque_kb > UINT64_MAX / 1024 ||
            tamano_kb > UINT64_MAX / 1024) {
            return SIMULACION_SIN_ESPACIO;
        }
        uint64_t utiles = bloque_kb * 1024 - ENLAZADA_BYTES_PUNTERO;
        uint64_t bytes = tamano_kb * 1024;
        uint64_t necesarios = bytes / utiles + (bytes % utiles != 0);
        return necesarios > libres ? SIMULACION_SIN_ESPACIO : SIMULACION_ERROR;
    }
    return SIMULACION_ERROR;
}

/* Si se llena la lista de archivos activos, hacerla mas grande en RAM. */
static bool asegurar_capacidad(Simulador *sim) {
    if (sim->cantidad_activos < sim->capacidad_archivos) {
        return true;
    }
    size_t nueva = sim->capacidad_archivos == 0 ? 8 : sim->capacidad_archivos * 2;
    if (nueva < sim->capacidad_archivos || nueva > SIZE_MAX / sizeof(Archivo)) {
        return false;
    }
    Archivo *memoria = realloc(sim->archivos, nueva * sizeof(Archivo));
    if (memoria == NULL) {
        return false;
    }
    memset(memoria + sim->capacidad_archivos, 0,
           (nueva - sim->capacidad_archivos) * sizeof(Archivo));
    sim->archivos = memoria;
    sim->capacidad_archivos = nueva;
    return true;
}

/* Elegir tamaño aleatorio, reservar bloques y añadir el archivo a la lista. */
static bool crear_archivo(Simulador *sim, uint64_t segundo) {
    uint64_t tamano = entero_aleatorio(sim,
                                      sim->configuracion.tamano_min_archivo_kb,
                                      sim->configuracion.tamano_max_archivo_kb);
    if (!asegurar_capacidad(sim) || sim->siguiente_id == UINT64_MAX) {
        sim->motivo_fin = SIMULACION_ERROR;
        return false;
    }
    Archivo nuevo = {0};
    if (!crear_segun_mecanismo(sim, &nuevo, sim->siguiente_id, tamano)) {
        sim->motivo_fin = clasificar_fallo(sim, tamano);
        registrar_fragmentacion(sim);
        if (sim->salida != NULL) {
            fprintf(sim->salida, "[t=%" PRIu64 "s] No se pudo crear archivo de %" PRIu64 " KB.\n",
                    segundo, tamano);
        }
        return false;
    }
    /* Solo ahora el nuevo archivo pasa a formar parte de los activos. */
    sim->archivos[sim->cantidad_activos++] = nuevo;
    ++sim->siguiente_id;
    ++sim->creados;
    registrar_fragmentacion(sim);
    if (sim->salida != NULL) {
        fprintf(sim->salida, "[t=%" PRIu64 "s] Creado archivo #%-3" PRIu64
                " | %" PRIu64 " KB\n", segundo, nuevo.id, nuevo.tamano_kb);
        mostrar_bloques(sim->salida, "Bloques de datos", nuevo.bloques_datos,
                        nuevo.cantidad_bloques_datos);
        if (nuevo.cantidad_bloques_indice > 0) {
            mostrar_bloques(sim->salida, "Bloques indice", nuevo.bloques_indice,
                            nuevo.cantidad_bloques_indice);
        }
    }
    return true;
}

/* Elegir archivo y posicion al azar para simular una lectura. */
static bool acceder_archivo(Simulador *sim, uint64_t segundo) {
    if (sim->cantidad_activos == 0) {
        if (sim->salida != NULL) {
            fprintf(sim->salida, "[t=%" PRIu64 "s] Acceso omitido: no hay archivos.\n", segundo);
        }
        return true;
    }
    size_t indice = (size_t)(siguiente_aleatorio(sim) % sim->cantidad_activos);
    Archivo *archivo = &sim->archivos[indice];
    uint64_t posicion = entero_aleatorio(sim, 0, archivo->tamano_kb - 1);
    size_t fisico = 0;
    size_t accesos = 0;
    size_t bloque_indice = 0;
    if (!acceder_segun_mecanismo(sim, archivo, posicion, &fisico, &accesos,
                                &bloque_indice)) {
        sim->motivo_fin = SIMULACION_ERROR;
        return false;
    }
    /* Guardar los accesos para calcular el promedio al final. */
    if (sim->accesos_realizados == UINT64_MAX ||
        accesos > UINT64_MAX - sim->suma_accesos) {
        sim->motivo_fin = SIMULACION_ERROR;
        return false;
    }
    ++sim->accesos_realizados;
    sim->suma_accesos += accesos;
    if (sim->salida != NULL) {
        fprintf(sim->salida, "[t=%" PRIu64 "s] Acceso al archivo #%-3" PRIu64
                " | posicion logica %" PRIu64 " KB -> ",
                segundo, archivo->id, posicion);
        if (sim->configuracion.mecanismo == ASIGNACION_INDEXADA) {
            fprintf(sim->salida, "bloque indice %zu (%zu indices recorridos) -> ",
                    bloque_indice, accesos - 1);
        }
        fprintf(sim->salida, "bloque fisico %zu | %zu accesos\n", fisico, accesos);
    }
    return true;
}

/* Elegir archivo al azar, liberar sus bloques y sacarlo de la lista. */
static bool eliminar_archivo(Simulador *sim, uint64_t segundo) {
    if (sim->cantidad_activos == 0) {
        if (sim->salida != NULL) {
            fprintf(sim->salida, "[t=%" PRIu64 "s] Eliminacion omitida: no hay archivos.\n", segundo);
        }
        return true;
    }
    size_t indice = (size_t)(siguiente_aleatorio(sim) % sim->cantidad_activos);
    uint64_t id = sim->archivos[indice].id;
    size_t cantidad_bloques = sim->archivos[indice].cantidad_bloques_datos +
                              sim->archivos[indice].cantidad_bloques_indice;
    if (!eliminar_segun_mecanismo(sim, &sim->archivos[indice])) {
        sim->motivo_fin = SIMULACION_ERROR;
        return false;
    }
    /* Rellenar el hueco con el ultimo archivo: no importa el orden de la lista. */
    size_t ultimo = sim->cantidad_activos - 1;
    if (indice != ultimo) {
        sim->archivos[indice] = sim->archivos[ultimo];
    }
    sim->archivos[ultimo] = (Archivo){0};
    --sim->cantidad_activos;
    ++sim->eliminados;
    registrar_fragmentacion(sim);
    if (sim->salida != NULL) {
        fprintf(sim->salida, "[t=%" PRIu64 "s] Eliminado archivo #%-3" PRIu64
                " | liberados %zu bloques\n", segundo, id, cantidad_bloques);
    }
    return true;
}

/* Guardar opciones, disco y semilla aleatoria antes de empezar. */
bool simulador_inicializar(Simulador *sim, Disco *disco,
                          const Configuracion *configuracion,
                          uint64_t semilla, FILE *salida) {
    if (sim == NULL || disco == NULL || disco->ocupados == NULL ||
        configuracion == NULL || sim->disco != NULL || sim->archivos != NULL ||
        configuracion->tamano_disco_mb == 0 ||
        configuracion->tamano_disco_mb > DISCO_MAX_MB ||
        configuracion->tamano_bloque_kb == 0 ||
        configuracion->tamano_min_archivo_kb == 0 ||
        configuracion->tamano_min_archivo_kb > configuracion->tamano_max_archivo_kb ||
        configuracion->mecanismo < ASIGNACION_CONTIGUA ||
        configuracion->mecanismo > ASIGNACION_INDEXADA ||
        disco->tamano_bloque_kb != configuracion->tamano_bloque_kb ||
        disco->capacidad_kb != configuracion->tamano_disco_mb * KB_POR_MB ||
        configuracion->tamano_bloque_kb > disco->capacidad_kb ||
        configuracion->tamano_max_archivo_kb > disco->capacidad_kb) {
        return false;
    }
    *sim = (Simulador){
        .disco = disco,
        .configuracion = *configuracion,
        .siguiente_id = 1,
        .estado_aleatorio = semilla == 0 ? UINT64_C(88172645463393265) : semilla,
        .motivo_fin = SIMULACION_EN_CURSO,
        .salida = salida
    };
    registrar_fragmentacion(sim);
    return true;
}

/* Cada llamada representa UN segundo; esto permite probar sin esperas reales. */
bool simulador_procesar_segundo(Simulador *sim, uint64_t segundo) {
    if (sim == NULL || sim->disco == NULL || sim->motivo_fin != SIMULACION_EN_CURSO ||
        segundo == 0 || segundo != sim->ultimo_segundo + 1) {
        if (sim != NULL && sim->motivo_fin == SIMULACION_EN_CURSO) {
            sim->motivo_fin = SIMULACION_ERROR;
        }
        return false;
    }
    sim->ultimo_segundo = segundo;
    /* 2, 4, 6, ...: se intenta crear un archivo cada dos segundos. */
    if (segundo % 2 == 0 && !crear_archivo(sim, segundo)) {
        return false;
    }
    /* 30, 35, 40, ...: ahora tambien hay consultas y eliminaciones. */
    if (segundo >= 30 && segundo % 5 == 0) {
        /* Primero consultar, luego eliminar: incluso con un solo archivo
         * ambos eventos ocurren en el segundo programado. */
        if (!acceder_archivo(sim, segundo) || !eliminar_archivo(sim, segundo)) {
            return false;
        }
    }
    if (sim->salida != NULL && (segundo % 2 == 0 ||
                                (segundo >= 30 && segundo % 5 == 0))) {
        fprintf(sim->salida, "    Disco: %zu/%zu bloques ocupados | fragmentacion: %zu bloques\n",
                sim->disco->cantidad_bloques - sim->disco->bloques_libres,
                sim->disco->cantidad_bloques, sim->fragmentacion_actual);
        fflush(sim->salida);
    }
    return true;
}

/* El reloj monotono evita acumular el tiempo de procesamiento en cada pausa. */
bool simulador_ejecutar(Simulador *sim) {
    if (sim == NULL || sim->disco == NULL || sim->motivo_fin != SIMULACION_EN_CURSO) {
        return false;
    }
    if (sim->salida != NULL) {
        fputs("\nIniciando simulacion (tiempo real)...\n", sim->salida);
        fflush(sim->salida);
    }
    struct timespec siguiente;
    if (clock_gettime(CLOCK_MONOTONIC, &siguiente) == -1) {
        sim->motivo_fin = SIMULACION_ERROR;
        return false;
    }

    while (sim->motivo_fin == SIMULACION_EN_CURSO) {
        /* Cada vencimiento se fija respecto al anterior, no al fin del evento. */
        ++siguiente.tv_sec;
        int error;
        do {
            error = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME,
                                    &siguiente, NULL);
        } while (error == EINTR);
        if (error != 0) {
            sim->motivo_fin = SIMULACION_ERROR;
            return false;
        }

        if (sim->ultimo_segundo == UINT64_MAX) {
            sim->motivo_fin = SIMULACION_ERROR;
            return false;
        }
        if (!simulador_procesar_segundo(sim, sim->ultimo_segundo + 1)) {
            break;
        }
    }
    return sim->motivo_fin != SIMULACION_ERROR;
}

/* Al terminar, reunir contadores y mostrar un resumen legible. */
void simulador_mostrar_estadisticas(const Simulador *sim) {
    if (sim == NULL || sim->disco == NULL || sim->salida == NULL) {
        return;
    }
    const char *motivo = "sin finalizar";
    switch (sim->motivo_fin) {
        case SIMULACION_EN_CURSO: break;
        case SIMULACION_SIN_ESPACIO: motivo = "espacio insuficiente"; break;
        case SIMULACION_FRAGMENTACION: motivo = "fragmentacion externa (contigua)"; break;
        case SIMULACION_ERROR: motivo = "error de simulacion"; break;
    }
    size_t ocupados = sim->disco->cantidad_bloques - sim->disco->bloques_libres;
    double utilizacion = sim->disco->cantidad_bloques == 0 ? 0.0 :
                         100.0 * (double)ocupados / (double)sim->disco->cantidad_bloques;
    double promedio = sim->accesos_realizados == 0 ? 0.0 :
                      (double)sim->suma_accesos / (double)sim->accesos_realizados;
    uint64_t ocupados_kb = (uint64_t)ocupados * sim->disco->tamano_bloque_kb;
    size_t mayor_tramo = sim->disco->bloques_libres - sim->fragmentacion_actual;
    fprintf(sim->salida, "\n===== ESTADISTICAS FINALES =====\n"
            "Motivo de termino: %s\n"
            "Tiempo simulado: %" PRIu64 " segundos\n"
            "Disco: %zu ocupados, %zu libres, %zu totales (%.2f%% usado)\n"
            "Espacio: %" PRIu64 " KB ocupados, %" PRIu64 " KB libres, "
            "%" PRIu64 " KB no asignables\n"
            "Archivos creados: %" PRIu64 "\n"
            "Archivos eliminados: %" PRIu64 "\n"
            "Archivos activos: %zu\n"
            "Fragmentacion externa: %zu bloques (%" PRIu64 " KB)\n"
            "Mayor tramo libre: %zu bloques\n"
            "Accesos realizados: %" PRIu64 "\n"
            "Total de accesos a bloques: %" PRIu64 "\n"
            "Promedio de accesos por consulta: %.2f%s\n",
            motivo, sim->ultimo_segundo,
            ocupados, sim->disco->bloques_libres, sim->disco->cantidad_bloques,
            utilizacion, ocupados_kb, disco_espacio_libre_kb(sim->disco),
            sim->disco->sobrante_kb, sim->creados, sim->eliminados, sim->cantidad_activos,
            sim->fragmentacion_actual,
            (uint64_t)sim->fragmentacion_actual * sim->disco->tamano_bloque_kb,
            mayor_tramo, sim->accesos_realizados, sim->suma_accesos, promedio,
            sim->accesos_realizados == 0 ? " (sin consultas)" : "");
}

/* Limpiar archivos activos, su memoria y el arreglo de archivos. */
void simulador_destruir(Simulador *sim) {
    if (sim == NULL) {
        return;
    }
    if (sim->disco != NULL) {
        for (size_t i = 0; i < sim->cantidad_activos; ++i) {
            if (!eliminar_segun_mecanismo(sim, &sim->archivos[i])) {
                /* En una simulacion sana nunca ocurre; evitar fuga de metadatos. */
                archivo_destruir(&sim->archivos[i]);
            }
        }
    }
    free(sim->archivos);
    *sim = (Simulador){0};
}
