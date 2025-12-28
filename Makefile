all: fs

fs: fs.o
	gcc -Wall -Werror -std=c11 -o fs fs.o

compile: fs.o

fs.o: fs.c fs-sim.h
	gcc -Wall -Werror -std=c11 -c fs.c

clean:
	rm -f fs fs.o

test: clean fs
	python3 test.py