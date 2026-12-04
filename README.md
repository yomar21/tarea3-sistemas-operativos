# Tarea 3 - Sistemas Operativos: simulador de asignacion de archivos

Simulador de almacenamiento secundario escrito en **C17**. Representa un disco
virtual dividido en bloques y compara los mecanismos de asignacion **contigua,
enlazada e indexada**. No crea archivos reales ni escribe datos en el disco:
solo mantiene sus metadatos y las posiciones fisicas asignadas.

## Requisitos y ejecucion (UNIX)

- Linux, Ubuntu o Ubuntu mediante WSL.
- Compilador GCC con soporte C17 y `make`.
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

Tambien se puede compilar manualmente con las banderas exigidas por la rubrica:

```sh
mkdir -p build
gcc -Wall -Wextra -std=c17 -Iinclude src/*.c -lpthread -o build/simulador
```

El Makefile utiliza ademas `-Wpedantic` para detectar advertencias adicionales.

## Parametros de entrada

El programa solicita, por teclado:

1. **Tamano del disco en MB** (entero positivo).
2. **Tamano de bloque en KB** (entero positivo, como maximo el disco).
3. **Mecanismo**: `1` contiguo, `2` enlazado o `3` indexado.
4. **Tamano minimo y maximo de archivos en KB** (enteros positivos, minimo
   menor o igual al maximo; cada valor debe ser menor o igual a la capacidad
   del disco en KB).

Se utiliza `1 MB = 1024 KB`. El disco se divide en bloques completos; si la
capacidad no es multiplo del tamano de bloque, se informa el sobrante no
asignable. El rango de tamanos de archivo se interpreta de manera inclusiva.
Se rechazan entradas no numericas, valores fuera del rango permitido y
opciones de mecanismo invalidas, solicitando nuevamente el dato.
El limite teorico de capacidad es `UINT64_MAX / 1048576` MB (para poder
convertirla a bytes). Se admiten hasta `UINT32_MAX` bloques: las direcciones
simuladas son de 32 bits y el ultimo valor se reserva conceptualmente para
el fin de una cadena. La cantidad tambien debe poder representarse en
`size_t`; el limite teorico no garantiza que exista RAM suficiente.

### Ejemplo para observar accesos y eliminaciones

Ejecutar `make run` e introducir estos valores, uno por pregunta:

```text
1
4
1
32
32
```

Corresponden a **1 MB**, bloques de **4 KB**, mecanismo **contiguo** y archivos
de **32 KB**. Se crean archivos cada 2 segundos; desde el segundo 30 aparecen
consultas y eliminaciones cada 5 segundos. Para observar los otros mecanismos,
repetir el ejemplo con opcion `2` o `3`. Esta configuracion permite observar
varios ciclos de acceso y eliminacion en los tres mecanismos. Los archivos
seleccionados y las posiciones consultadas pueden variar entre ejecuciones.
Si se utiliza un rango de tamanos distintos, el tiempo de termino tambien
puede variar.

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
  las estadisticas y la finalizacion.
- `src/configuracion.c` solicita y valida los parametros de entrada.
- `src/main.c` coordina la configuracion, inicializacion, ejecucion y limpieza.

### Diferencias entre los tres mecanismos

| Mecanismo | Uso de bloques | Costo de localizar un bloque |
| --- | --- | --- |
| **Contiguo** | Datos en bloques consecutivos; busqueda *first fit*. | **1 acceso**. |
| **Enlazado** | Bloques no necesariamente consecutivos. Se reservan **4 bytes por bloque** para el puntero al siguiente. | **Un acceso por bloque recorrido**, incluido el destino. |
| **Indexado** | Bloques de datos en posiciones libres y bloques indice encadenados, con direcciones de **4 bytes**. | **Un acceso por indice recorrido**, mas uno al bloque de datos (2 si basta el primero). |

Ejemplo con bloques de **4 KB** y un archivo de **64 KB**:

- Contiguo: `16` bloques de datos.
- Enlazado: `17` bloques de datos (cada bloque admite `4096 - 4 = 4092`
  bytes utiles, por el puntero).
- Indexado: `16` bloques de datos y `1` bloque indice; este ultimo admite
  `4096 / 4 - 1 = 1023` direcciones de datos y una de enlace.

Se adopta un modelo de bloques indice encadenados. Cada indice reserva
4 bytes para apuntar al siguiente (o marcar el fin de la cadena, incluso
si hay un solo indice). Si `B` es el tamano del bloque en KB, caben
`P = B * 256 - 1` direcciones de datos por indice. Para `D` bloques de datos
se reservan `ceil(D / P)` bloques indice, ademas de los datos.

Solo el primer indice es accesible directamente desde los metadatos. Las
listas en RAM representan los enlaces simulados; no se supone acceso gratis
a los indices posteriores. Se recorren los indices desde el primero hasta
el que corresponde al bloque logico de datos `j`, numerado desde cero:
`floor(j / P) + 2` accesos al disco (indices recorridos mas el bloque de datos).
La salida muestra el ultimo bloque indice leido, cuantos indices se recorrieron
y el bloque fisico de datos. Todos los indices se contabilizan y se liberan.
No se implementa un arbol multinivel ni se almacenan datos reales.

Por ejemplo, con bloques de 1 KB, un archivo de 513 KB usa 513 bloques de
datos y 3 indices (516 bloques en total). Las posiciones 0 a 254 cuestan
2 accesos, las posiciones 255 a 509 cuestan 3, y las posiciones 510 a 512
cuestan 4.

Las posiciones logicas consultadas se expresan en **KB desde cero**. La salida
muestra el bloque fisico y el numero de accesos estimado bajo las reglas
anteriores. Los bloques se numeran desde `0`.

La eliminacion valida los bloques antes de liberarlos. En indexada y en las
cadenas enlazadas generadas por el simulador (orden fisico creciente), esta
validacion es lineal en la cantidad de bloques y no requiere memoria auxiliar.
En enlazada, si se recibe una cadena desordenada, se comprueban todos los pares
para detectar duplicados sin alterar el orden logico.

Las listas de mas de 20 bloques se muestran resumidas (primeros y ultimos 10).
El registro interno siempre conserva todas las posiciones. Para verlas todas:

```sh
SIMULADOR_BLOQUES_COMPLETOS=1 make run
```

### Eventos y finalizacion

- Desde `t=2s`: intento de creacion cada **2 segundos** con un tamano aleatorio
  dentro del rango configurado.
- Desde `t=30s`: **acceso** a un archivo aleatorio y **eliminacion** de un
  archivo aleatorio, cada **5 segundos**. Las selecciones son independientes,
  por lo que ambos eventos pueden corresponder al mismo archivo.
- Cuando coinciden varios eventos en un mismo segundo, se procesa primero la
  **creacion**, luego el **acceso** y finalmente la **eliminacion**.
- Una eliminacion devuelve al disco todos los bloques del archivo, incluidos
  los indices si los hay. Los bloques quedan disponibles para reutilizarse.
- El simulador termina si una nueva creacion no se puede asignar por falta de
  capacidad, o por falta de un tramo libre suficientemente largo en el
  mecanismo contiguo. Si la creacion falla, los otros eventos de ese segundo
  ya no se ejecutan.

El programa utiliza `CLOCK_MONOTONIC` y esperas absolutas de un segundo en
`make run`, evitando que el tiempo de procesamiento se acumule en cada pausa.
Si el sistema se retrasa, procesa los segundos pendientes sin saltar eventos;
no se garantiza tiempo real duro. La mayoria de las pruebas utilizan pasos
de tiempo **virtuales**, sin esperas, para verificar muchas operaciones
rapidamente; una prueba corta ejecuta el reloj real.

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
porcentaje de uso sobre los bloques asignables, espacio ocupado/libre/no
asignable en KB, cantidad de archivos creados/eliminados/activos,
fragmentacion externa actual, mayor tramo libre consecutivo, cantidad de
consultas, total de accesos a bloques y **promedio de accesos por consulta**.
Si no hubo consultas, ese promedio se muestra como `0.00 (sin consultas)`.

## Pruebas

```sh
make test
```

Incluye ocho suites: disco, metadatos de archivo, configuracion por teclado,
contigua, enlazada, indexada, simulacion temporal e integracion completa. La
**prueba de integracion completa** se ejecuta para
los tres mecanismos con cinco semillas reproducibles cada uno, mas cinco
ciclos completos con varios indices por archivo. Verifica, entre otras cosas:

- Que las entradas invalidas, desbordamientos y EOF se manejen sin modificar
  parcialmente la configuracion.
- Que ninguna posicion fisica quede asociada a dos archivos activos.
- Que los contadores de bloques y archivos coincidan con el registro.
- Que los bloques de datos e indice se contabilicen correctamente.
- Que la localizacion logica apunte al bloque fisico esperado y tenga el costo
  de acceso correspondiente al mecanismo.
- Que se produzcan accesos y eliminaciones a partir del segundo 30, que la
  simulacion termine y que la destruccion devuelva todos los bloques.
- Que las estadisticas finales incluyan los campos pedidos y el promedio
  numerico correcto de accesos.
- Que los limites entre indices, el costo de recorrerlos y el bloque indice
  mostrado sean correctos, incluso con indices separados fisicamente.
- Que una semilla fija produzca tamanos y posiciones esperados, que los
  accesos precedan a las eliminaciones y que el reloj real ejecute una
  simulacion corta en aproximadamente dos segundos.

Las aserciones de las ocho suites se mantienen activas incluso si se compila
con `-DNDEBUG`. La prueba temporal real admite un margen por planificacion;
una maquina muy sobrecargada puede exceder ese margen.

La prueba de integracion procesa segundos virtuales: **no necesita esperar** a
que transcurran minutos en tiempo real. `make test` comprueba invariantes de
funcionamiento, pero no sustituye la demostracion manual en UNIX ni la revision
de memoria con herramientas como Valgrind si estan disponibles.

Para comprobar advertencias estrictas y memoria en Linux/WSL con GCC:

```sh
make clean
make CFLAGS='-std=c17 -Wall -Wextra -Wpedantic -Werror' all test
make clean
make CFLAGS='-std=c17 -Wall -Wextra -Wpedantic -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie' LDFLAGS='-fsanitize=address,undefined -no-pie' all test
make clean
make
```

Las banderas de sanitizacion se utilizan solo para las pruebas y no son
necesarias para la compilacion normal.
