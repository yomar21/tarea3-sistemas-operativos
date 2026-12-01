/*
 * MAIN.C - Punto de entrada del programa.
 * Orden para entenderlo: leer opciones -> crear disco -> iniciar simulador
 * -> ejecutar -> mostrar resumen -> liberar memoria.
 * La logica de asignacion NO se programa aqui: esta en los otros modulos.
 */

#include "configuracion.h"
#include "disco.h"
#include "simulador.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int main(void) {
    printf("Tarea 3 - Sistemas Operativos\n");
    printf("Simulador de asignacion de archivos\n");
    /* Paso 1: pedir tamaños y tipo de asignacion. */
    Configuracion configuracion;
    if (!configuracion_leer(&configuracion)) {
        fprintf(stderr, "\nNo se pudo completar la configuracion: "
                        "la entrada termino o no pudo leerse.\n");
        return EXIT_FAILURE;
    }

    const char *nombres_mecanismos[] = {"Contiguo", "Enlazado", "Indexado"};
    printf("\nConfiguracion registrada:\n");
    printf("Disco: %" PRIu64 " MB\n", configuracion.tamano_disco_mb);
    printf("Bloque: %" PRIu64 " KB\n", configuracion.tamano_bloque_kb);
    printf("Mecanismo: %s\n", nombres_mecanismos[configuracion.mecanismo - 1]);
    printf("Archivos: %" PRIu64 " a %" PRIu64 " KB\n",
           configuracion.tamano_min_archivo_kb,
           configuracion.tamano_max_archivo_kb);

    /* Paso 2: crear las casillas del disco virtual, todas inicialmente libres. */
    Disco disco = {0};
    if (!disco_inicializar(&disco, configuracion.tamano_disco_mb,
                           configuracion.tamano_bloque_kb)) {
        fprintf(stderr, "No se pudo inicializar el disco: tamanos no "
                        "representables o memoria insuficiente.\n");
        return EXIT_FAILURE;
    }

    printf("\nDisco inicializado:\n");
    printf("Bloques totales: %zu\n", disco.cantidad_bloques);
    printf("Bloques libres: %zu\n", disco.bloques_libres);
    printf("Bloques ocupados: %zu\n",
           disco.cantidad_bloques - disco.bloques_libres);
    printf("Espacio disponible: %" PRIu64 " KB\n", disco_espacio_libre_kb(&disco));
    printf("Sobrante fuera de los bloques: %" PRIu64 " KB\n", disco.sobrante_kb);

    /* Paso 3: el simulador administrara los archivos sobre ese disco. */
    Simulador simulador = {0};
    if (!simulador_inicializar(&simulador, &disco, &configuracion,
                              (uint64_t)time(NULL), stdout)) {
        fputs("Error al inicializar la simulacion.\n", stderr);
        disco_destruir(&disco);
        return EXIT_FAILURE;
    }

    /* Paso 4: ejecutar eventos hasta que ya no se pueda crear un archivo. */
    bool resultado = simulador_ejecutar(&simulador);
    simulador_mostrar_estadisticas(&simulador);
    /* Paso 5: devolver toda la memoria utilizada antes de salir. */
    simulador_destruir(&simulador);
    disco_destruir(&disco);
    return resultado ? EXIT_SUCCESS : EXIT_FAILURE;
}
