CC := gcc
CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 -Iinclude

.PHONY: all test clean

all: aegis-cpu

aegis-cpu: src/main.c src/aegis_cpu.c include/aegis_cpu.h
	$(CC) $(CFLAGS) src/main.c src/aegis_cpu.c -o aegis-cpu

test: tests/test_aegis_cpu.c src/aegis_cpu.c include/aegis_cpu.h
	$(CC) $(CFLAGS) tests/test_aegis_cpu.c src/aegis_cpu.c -o test_aegis_cpu
	./test_aegis_cpu

clean:
	rm -f aegis-cpu test_aegis_cpu
	rm -rf build
