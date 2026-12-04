# MAKEFILE - Instrucciones para compilar el proyecto en Linux/WSL.
# make compila, make run ejecuta, make test comprueba, make clean limpia.
# Cuando se agregue un archivo src/*.c se compila automaticamente;
# si se agrega un test nuevo, hay que agregarle una regla y sumarlo a test.


CC := gcc
CPPFLAGS := -Iinclude
CFLAGS := -std=c17 -Wall -Wextra -Wpedantic
LDLIBS := -lpthread

TARGET := build/simulador
TEST_TARGET := build/test_disco
TEST_CONTIGUA := build/test_contigua
TEST_ENLAZADA := build/test_enlazada
TEST_INDEXADA := build/test_indexada
TEST_SIMULADOR := build/test_simulador
TEST_INTEGRACION := build/test_integracion
TEST_ARCHIVO := build/test_archivo
TEST_CONFIGURACION := build/test_configuracion
SOURCES := $(wildcard src/*.c)
OBJECTS := $(patsubst src/%.c,build/%.o,$(SOURCES))
DEPS := $(OBJECTS:.o=.d)

.PHONY: all run test clean

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(LDFLAGS) $(OBJECTS) $(LDLIBS) -o $@

build/%.o: src/%.c Makefile | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build:
	mkdir -p build

run: $(TARGET)
	./$(TARGET)

$(TEST_TARGET): tests/test_disco.c build/disco.o include/disco.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) tests/test_disco.c build/disco.o $(LDLIBS) -o $@

$(TEST_CONTIGUA): tests/test_contigua.c build/archivo.o build/contigua.o build/disco.o include/archivo.h include/contigua.h include/disco.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) tests/test_contigua.c build/archivo.o build/contigua.o build/disco.o $(LDLIBS) -o $@

$(TEST_ENLAZADA): tests/test_enlazada.c build/archivo.o build/contigua.o build/enlazada.o build/disco.o include/archivo.h include/contigua.h include/enlazada.h include/disco.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) tests/test_enlazada.c build/archivo.o build/contigua.o build/enlazada.o build/disco.o $(LDLIBS) -o $@

$(TEST_INDEXADA): tests/test_indexada.c build/archivo.o build/contigua.o build/indexada.o build/disco.o include/archivo.h include/contigua.h include/indexada.h include/disco.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) tests/test_indexada.c build/archivo.o build/contigua.o build/indexada.o build/disco.o $(LDLIBS) -o $@

$(TEST_SIMULADOR): tests/test_simulador.c build/simulador.o build/archivo.o build/contigua.o build/enlazada.o build/indexada.o build/disco.o include/simulador.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) tests/test_simulador.c build/simulador.o build/archivo.o build/contigua.o build/enlazada.o build/indexada.o build/disco.o $(LDLIBS) -o $@

# Prueba de conjunto: combina los tres metodos con varias creaciones y borrados.
$(TEST_INTEGRACION): tests/test_integracion.c build/simulador.o build/archivo.o build/contigua.o build/enlazada.o build/indexada.o build/disco.o include/simulador.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) tests/test_integracion.c build/simulador.o build/archivo.o build/contigua.o build/enlazada.o build/indexada.o build/disco.o $(LDLIBS) -o $@

$(TEST_ARCHIVO): tests/test_archivo.c build/archivo.o include/archivo.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) tests/test_archivo.c build/archivo.o $(LDLIBS) -o $@

$(TEST_CONFIGURACION): tests/test_configuracion.c build/configuracion.o include/configuracion.h include/disco.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) tests/test_configuracion.c build/configuracion.o $(LDLIBS) -o $@

test: $(TEST_TARGET) $(TEST_CONTIGUA) $(TEST_ENLAZADA) $(TEST_INDEXADA) $(TEST_SIMULADOR) $(TEST_INTEGRACION) $(TEST_ARCHIVO) $(TEST_CONFIGURACION)
	./$(TEST_TARGET)
	./$(TEST_CONTIGUA)
	./$(TEST_ENLAZADA)
	./$(TEST_INDEXADA)
	./$(TEST_SIMULADOR)
	./$(TEST_INTEGRACION)
	./$(TEST_ARCHIVO)
	./$(TEST_CONFIGURACION)

clean:
	rm -f build/*.o build/*.d $(TARGET) $(TEST_TARGET) $(TEST_CONTIGUA) $(TEST_ENLAZADA) $(TEST_INDEXADA) $(TEST_SIMULADOR) $(TEST_INTEGRACION) $(TEST_ARCHIVO) $(TEST_CONFIGURACION)

-include $(DEPS)
