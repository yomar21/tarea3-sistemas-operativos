/*
 * CONFIGURACION.C - Preguntas que aparecen al iniciar el programa.
 * Esta parte comprueba las respuestas antes de construir el disco.
 * Asi evitamos empezar una simulacion con tamanos imposibles.
 */

#include "configuracion.h"
#include "disco.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#define KB_POR_MB UINT64_C(1024)

/* Preguntar hasta recibir un numero valido o hasta que se cierre la entrada. */
static bool leer_entero(const char *mensaje, uint64_t minimo,
                        uint64_t maximo, uint64_t *resultado) {
    char linea[128];

    /* Este ciclo se repite si la persona escribe letras o valores fuera de rango. */
    for (;;) {
        fputs(mensaje, stdout);
        fflush(stdout);

        /* Leer una linea completa, incluso si contiene caracteres NUL.
         * Una entrada larga o invalida no se convierte en otra respuesta. */
        size_t longitud = 0;
        bool demasiado_larga = false;
        bool contiene_nul = false;
        int caracter;
        while ((caracter = getchar()) != '\n' && caracter != EOF) {
            if (caracter == '\0') {
                contiene_nul = true;
            }
            if (longitud < sizeof linea - 1) {
                linea[longitud++] = (char)caracter;
            } else {
                demasiado_larga = true;
            }
        }
        if (ferror(stdin) || (caracter == EOF && longitud == 0)) {
            return false;
        }
        if (demasiado_larga) {
            puts("Entrada demasiado larga. Intente nuevamente.");
            continue;
        }
        if (contiene_nul) {
            puts("Entrada invalida. Intente nuevamente.");
            continue;
        }
        linea[longitud] = '\0';

        /* Saltar espacios al comienzo, por ejemplo antes de "  4". */
        char *inicio = linea;
        while (isspace((unsigned char)*inicio)) {
            ++inicio;
        }

        /* strtoumax convierte el texto a numero solo cuando empieza con un digito. */
        if (isdigit((unsigned char)*inicio)) {
            char *fin;
            errno = 0;
            uintmax_t valor = strtoumax(inicio, &fin, 10);
            int error_conversion = errno;

            while (isspace((unsigned char)*fin)) {
                ++fin;
            }

            if (error_conversion == 0 && *fin == '\0' &&
                valor >= minimo && valor <= maximo) {
                *resultado = (uint64_t)valor;
                return true;
            }
        }

        printf("Entrada invalida. Ingrese un entero entre %" PRIu64
               " y %" PRIu64 ".\n", minimo, maximo);
    }
}

/* Guardamos primero las respuestas en "nueva" y confirmamos solo al final. */
bool configuracion_leer(Configuracion *configuracion) {
    if (configuracion == NULL) {
        return false;
    }

    Configuracion nueva = {0};
    uint64_t opcion;

    if (!leer_entero("Tamano del disco (MB): ", 1, DISCO_MAX_MB,
                     &nueva.tamano_disco_mb)) {
        return false;
    }

    /* Como el disco esta en MB, lo convertimos a KB para comparar tamanos. */
    uint64_t capacidad_kb = nueva.tamano_disco_mb * KB_POR_MB;
    /* Limitar la cantidad de bloques a las direcciones y la RAM representables. */
    uint64_t max_bloques = DISCO_MAX_BLOQUES;
    if (max_bloques > SIZE_MAX / sizeof(bool)) {
        max_bloques = SIZE_MAX / sizeof(bool);
    }
    /* floor(capacidad / bloque) <= max_bloques. */
    uint64_t bloque_minimo = capacidad_kb / (max_bloques + 1) + 1;
    if (!leer_entero("Tamano del bloque (KB): ", bloque_minimo, capacidad_kb,
                     &nueva.tamano_bloque_kb)) {
        return false;
    }

    puts("Mecanismo de asignacion: 1. Contiguo  2. Enlazado  3. Indexado");
    if (!leer_entero("Seleccione una opcion (1-3): ", 1, 3, &opcion)) {
        return false;
    }
    nueva.mecanismo = (MecanismoAsignacion)opcion;

    if (!leer_entero("Tamano minimo de archivo (KB): ", 1, capacidad_kb,
                     &nueva.tamano_min_archivo_kb) ||
        !leer_entero("Tamano maximo de archivo (KB): ",
                     nueva.tamano_min_archivo_kb, capacidad_kb,
                     &nueva.tamano_max_archivo_kb)) {
        return false;
    }

    *configuracion = nueva;
    return true;
}
