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

/* Generador simple con estado propio: facilita reproducir las pruebas. */
static uint64_t siguiente_aleatorio(Simulador *simulador) {
    uint64_t x = simulador->estado_aleatorio;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    simulador->estado_aleatorio = x;
    return x * UINT64_C(2685821657736338717);
}

static uint64_t entero_aleatorio(Simulador *simulador, uint64_t minimo,
                                 uint64_t maximo) {
    return minimo + siguiente_aleatorio(simulador) % (maximo - minimo + 1);
}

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

static bool acceder_segun_mecanismo(Simulador *sim, const Archivo *archivo,
                                    uint64_t posicion_kb, size_t *fisico,
                                    size_t *accesos) {
    switch (sim->configuracion.mecanismo) {
        case ASIGNACION_CONTIGUA:
            return contigua_acceder(sim->disco, archivo, posicion_kb, fisico, accesos);
        case ASIGNACION_ENLAZADA:
            return enlazada_acceder(sim->disco, archivo, posicion_kb, fisico, accesos);
        case ASIGNACION_INDEXADA:
            return indexada_acceder(sim->disco, archivo, posicion_kb, fisico, accesos);
    }
    return false;
}

static void registrar_fragmentacion(Simulador *sim) {
    sim->fragmentacion_actual = contigua_fragmentacion_externa_bloques(sim->disco);
}

static void mostrar_bloques(FILE *salida, const char *nombre,
                            const size_t *bloques, size_t cantidad) {
    fprintf(salida, "    %s (%zu): [", nombre, cantidad);
    for (size_t i = 0; i < cantidad; ++i) {
        fprintf(salida, "%s%zu", i ? ", " : "", bloques[i]);
    }
    fputs("]\n", salida);
}

/* Distingue el motivo de un fallo segun la capacidad efectiva del metodo. */
static MotivoFin clasificar_fallo(const Simulador *sim, uint64_t tamano_kb) {
    uint64_t bloque_kb = sim->disco->tamano_bloque_kb;
    size_t libres = sim->disco->bloques_libres;
    uint64_t datos = tamano_kb / bloque_kb + (tamano_kb % bloque_kb != 0);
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
        if (bloque_kb > UINT64_MAX / 1024) {
            return SIMULACION_ERROR;
        }
        uint64_t por_indice = bloque_kb * 1024 / INDEXADA_BYTES_PUNTERO;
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
    if (!acceder_segun_mecanismo(sim, archivo, posicion, &fisico, &accesos)) {
        sim->motivo_fin = SIMULACION_ERROR;
        return false;
    }
    ++sim->accesos_realizados;
    sim->suma_accesos += accesos;
    if (sim->salida != NULL) {
        fprintf(sim->salida, "[t=%" PRIu64 "s] Acceso al archivo #%-3" PRIu64
                " | posicion logica %" PRIu64 " KB -> bloque fisico %zu | %zu accesos\n",
                segundo, archivo->id, posicion, fisico, accesos);
    }
    return true;
}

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

bool simulador_inicializar(Simulador *sim, Disco *disco,
                          const Configuracion *configuracion,
                          uint64_t semilla, FILE *salida) {
    if (sim == NULL || disco == NULL || disco->ocupados == NULL ||
        configuracion == NULL || sim->disco != NULL || sim->archivos != NULL ||
        configuracion->tamano_min_archivo_kb == 0 ||
        configuracion->tamano_min_archivo_kb > configuracion->tamano_max_archivo_kb ||
        configuracion->mecanismo < ASIGNACION_CONTIGUA ||
        configuracion->mecanismo > ASIGNACION_INDEXADA ||
        disco->tamano_bloque_kb != configuracion->tamano_bloque_kb ||
        disco->capacidad_kb / 1024 != configuracion->tamano_disco_mb) {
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

bool simulador_procesar_segundo(Simulador *sim, uint64_t segundo) {
    if (sim == NULL || sim->disco == NULL || sim->motivo_fin != SIMULACION_EN_CURSO ||
        segundo == 0 || segundo != sim->ultimo_segundo + 1) {
        if (sim != NULL && sim->motivo_fin == SIMULACION_EN_CURSO) {
            sim->motivo_fin = SIMULACION_ERROR;
        }
        return false;
    }
    sim->ultimo_segundo = segundo;
    if (segundo % 2 == 0 && !crear_archivo(sim, segundo)) {
        return false;
    }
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

bool simulador_ejecutar(Simulador *sim) {
    if (sim == NULL || sim->disco == NULL || sim->motivo_fin != SIMULACION_EN_CURSO) {
        return false;
    }
    if (sim->salida != NULL) {
        fputs("\nIniciando simulacion (tiempo real)...\n", sim->salida);
        fflush(sim->salida);
    }
    while (sim->motivo_fin == SIMULACION_EN_CURSO) {
        struct timespec espera = { .tv_sec = 1, .tv_nsec = 0 };
        while (nanosleep(&espera, &espera) == -1) {
            if (errno != EINTR) {
                sim->motivo_fin = SIMULACION_ERROR;
                return false;
            }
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
    fprintf(sim->salida, "\n===== ESTADISTICAS FINALES =====\n"
            "Motivo de termino: %s\n"
            "Tiempo simulado: %" PRIu64 " segundos\n"
            "Disco: %zu ocupados, %zu libres, %zu totales (%.2f%% usado)\n"
            "Archivos creados: %" PRIu64 "\n"
            "Archivos eliminados: %" PRIu64 "\n"
            "Archivos activos: %zu\n"
            "Fragmentacion externa: %zu bloques (%.2f KB)\n"
            "Accesos realizados: %" PRIu64 "\n"
            "Promedio de accesos por consulta: %.2f\n",
            motivo, sim->ultimo_segundo,
            ocupados, sim->disco->bloques_libres, sim->disco->cantidad_bloques,
            utilizacion, sim->creados, sim->eliminados, sim->cantidad_activos,
            sim->fragmentacion_actual,
            (double)sim->fragmentacion_actual * (double)sim->disco->tamano_bloque_kb,
            sim->accesos_realizados, promedio);
}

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
