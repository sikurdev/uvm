CXX ?= g++
CXXFLAGS ?= -std=c++20 -O3 -DNDEBUG -Wall -Wextra -Wpedantic

.PHONY: all clean run assemble test

all: bin/uvm bin/uasm

bin:
	mkdir -p bin

bin/uvm: bin src/uvm.cpp src/uvm_format.hpp
	$(CXX) $(CXXFLAGS) src/uvm.cpp -o bin/uvm

bin/uasm: bin src/uasm.cpp src/uvm_format.hpp
	$(CXX) $(CXXFLAGS) src/uasm.cpp -o bin/uasm

assemble: bin/uasm
	bin/uasm programs/fib20.uasm programs/fib20.uvm

run: all assemble
	bin/uvm programs/fib20.uvm

test: run

clean:
	rm -f bin/uvm bin/uasm programs/fib20.uvm
