# Tarea 3 - Sistemas Operativos: simulador de asignacion de archivos

Simulador de almacenamiento secundario escrito en **C11**. Representa un disco
virtual dividido en bloques y compara los mecanismos de asignacion **contigua,
enlazada e indexada**. No crea archivos reales ni escribe datos en el disco:
solo mantiene sus metadatos y las posiciones fisicas asignadas.

## Requisitos y ejecucion (UNIX)

- Linux, Ubuntu o Ubuntu mediante WSL.
- Compilador C con soporte C11 (`cc` o `gcc`) y `make`.
- En Ubuntu/WSL, si faltan herramientas: `sudo apt install build-essential`.

Desde la carpeta raiz del repositorio:

```sh
make          # Compila el ejecutable build/simulador
make run      # Compila si hace falta y ejecuta el simulador
make test     # Ejecuta las pruebas automatizadas
make clean    # Elimina archivos generados por la compilacion
```

Tambien puede ejecutarse directamente con `./build/simulador` despues de
compilar. **La entrega debe compilarse y ejecutarse en un ambiente UNIX.**

## Parametros de entrada

El programa solicita, por teclado:

1. **Tamano del disco en MB** (entero positivo).
2. **Tamano de bloque en KB** (entero positivo, como maximo el disco).
3. **Mecanismo**: `1` contiguo, `2` enlazado o `3` indexado.
4. **Tamano minimo y maximo de archivos en KB** (enteros positivos, minimo
   menor o igual al maximo; el programa limita cada tamano al disco).

Se utiliza `1 MB = 1024 KB`. El disco se divide en bloques completos; si la
capacidad no es multiplo del tamano de bloque, se informa el sobrante no
asignable. El rango de tamanos de archivo se interpreta de manera inclusiva.

### Ejemplo para observar accesos y eliminaciones

Ejecutar `make run` e introducir estos valores, uno por pregunta:

```text
1
4
1
64
64
```

Corresponden a **1 MB**, bloques de **4 KB**, mecanismo **contiguo** y archivos
de **64 KB**. Se crean archivos cada 2 segundos; desde el segundo 30 aparecen
consultas y eliminaciones cada 5 segundos. Para observar los otros mecanismos,
repetir el ejemplo con opcion `2` o `3`. Como la secuencia es aleatoria, los
archivos seleccionados y el tiempo de termino pueden cambiar entre ejecuciones.

### Ejemplo para terminar por falta de espacio rapidamente

```text
1
4
1
1024
1024
```

El primer archivo ocupa los 256 bloques en el segundo 2; el siguiente intento,
en el segundo 4, termina por falta de espacio. No aparecen accesos ni
eliminaciones porque el programa termina antes del segundo 30.

## Como funciona

### Disco y registro de archivos

- `src/disco.c` mantiene el arreglo de bloques ocupados/libres y sus contadores.
- `src/archivo.c` guarda por archivo: identificador, tamano, lista ordenada de
  bloques de datos y, cuando corresponda, lista de bloques indice.
- Los modulos `src/contigua.c`, `src/enlazada.c` y `src/indexada.c` reservan,
  consultan y liberan esos bloques segun la estrategia.
- `src/simulador.c` administra los archivos activos, los eventos periodicos,
  las estadísticas y la finalizacion. `src/main.c` solicita la configuracion.

### Diferencias entre los tres mecanismos

| Mecanismo | Uso de bloques | Costo de localizar un bloque |
| --- | --- | --- |
| **Contiguo** | Datos en bloques consecutivos; busqueda *first fit*. | **1 acceso**. |
| **Enlazado** | Bloques no necesariamente consecutivos. Se reservan **4 bytes por bloque** para el puntero al siguiente. | **Un acceso por bloque recorrido**, incluido el destino. |
| **Indexado** | Bloques de datos en posiciones libres y bloques indice adicionales, con direcciones de **4 bytes**. | **2 accesos**: bloque indice y bloque de datos. |

Ejemplo con bloques de **4 KB** y un archivo de **64 KB**:

- Contiguo: `16` bloques de datos.
- Enlazado: `17` bloques de datos (cada bloque admite `4096 - 4 = 4092`
  bytes utiles, por el puntero).
- Indexado: `16` bloques de datos y `1` bloque indice; este ultimo admite
  `4096 / 4 = 1024` direcciones.

Para archivos indexados mayores que la capacidad de un bloque indice, la
simulacion permite varios bloques indice, registrados en los metadatos del
archivo; no implementa un arbol de indices ni crea archivos reales.

Las posiciones logicas consultadas se expresan en **KB desde cero**. La salida
muestra el bloque fisico y el numero de accesos estimado bajo las reglas
anteriores. Los bloques se numeran desde `0`.

### Eventos y finalizacion

- Desde `t=2s`: intento de creacion cada **2 segundos** con un tamano aleatorio
  dentro del rango configurado.
- Desde `t=30s`: **acceso** a un archivo aleatorio y **eliminacion** de otro
  archivo aleatorio, cada **5 segundos**.
- Cuando coinciden varios eventos en un mismo segundo, se procesa primero la
  **creacion**, luego el **acceso** y finalmente la **eliminacion**.
- Una eliminacion devuelve al disco todos los bloques del archivo, incluidos
  los indices si los hay. Los bloques quedan disponibles para reutilizarse.
- El simulador termina si una nueva creacion no se puede asignar por falta de
  capacidad, o por falta de un tramo libre suficientemente largo en el
  mecanismo contiguo. Si la creacion falla, los otros eventos de ese segundo
  ya no se ejecutan.

El programa utiliza un reloj real en `make run` (aproximadamente un segundo por
paso). Las pruebas utilizan pasos de tiempo **virtuales**, sin esperas, por lo
que permiten verificar muchas operaciones rapidamente.

### Fragmentacion externa y estadisticas

La metrica utilizada es:

```text
fragmentacion externa (bloques) = bloques libres - mayor tramo libre consecutivo
```

Esta metrica resume cuanto espacio libre no pertenece al mayor segmento libre.
Es especialmente relevante para asignacion **contigua**; en enlazada e indexada
los bloques dispersos pueden utilizarse igualmente. No representa el espacio
no utilizado dentro del ultimo bloque de un archivo (fragmentacion interna).

Al terminar se muestran el motivo del termino, tiempo, bloques usados/libres,
porcentaje de uso, cantidad de archivos creados/eliminados/activos,
fragmentacion externa actual, cantidad de consultas y **promedio de accesos
por consulta**. Si no hubo consultas, ese promedio se muestra como `0.00`.

## Pruebas

```sh
make test
```

Incluye pruebas unitarias de disco, contigua, enlazada e indexada, pruebas de
eventos y situaciones de fallo, y una **prueba de integracion completa** para
los tres mecanismos con cinco semillas reproducibles cada uno. Verifica, entre
otras cosas:

- Que ninguna posicion fisica quede asociada a dos archivos activos.
- Que los contadores de bloques y archivos coincidan con el registro.
- Que los bloques de datos e indice se contabilicen correctamente.
- Que la localizacion logica apunte al bloque fisico esperado y tenga el costo
  de acceso correspondiente al mecanismo.
- Que se produzcan accesos y eliminaciones a partir del segundo 30, que la
  simulacion termine y que la destruccion devuelva todos los bloques.
- Que las estadisticas finales incluyan los campos pedidos.

La prueba de integracion procesa segundos virtuales: **no necesita esperar** a
que transcurran minutos en tiempo real. `make test` comprueba invariantes de
funcionamiento, pero no sustituye la demostracion manual en UNIX ni la revision
de memoria con herramientas como Valgrind si estan disponibles.
