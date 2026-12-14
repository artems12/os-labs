.PHONY: all clean

all: lib1.so lib2.so prog1 prog2

lib1.so: lib1.c contracts.h
	gcc -fPIC -shared lib1.c -o lib1.so -lm

lib2.so: lib2.c contracts.h
	gcc -fPIC -shared lib2.c -o lib2.so -lm

prog1: prog1.c lib1.so
	gcc prog1.c -L. -l1 -Wl,-rpath,. -o prog1

prog2: prog2.c lib1.so lib2.so
	gcc prog2.c -ldl -o prog2

clean:
	rm -f lib1.so lib2.so prog1 prog2
