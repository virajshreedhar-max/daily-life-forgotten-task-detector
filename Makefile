# ------------------------------------------------------------------
# Daily Life Forgotten Task Detector (DLFTD)
# ------------------------------------------------------------------
CC      ?= cc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter
CPPFLAGS+= -D_POSIX_C_SOURCE=200809L
LDFLAGS ?=
LDLIBS  ?=

SRC := $(wildcard backend/*.c)
OBJ := $(SRC:.c=.o)
BIN := dfltd

.PHONY: all run seed clean selftest

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJ) $(LDLIBS)

backend/%.o: backend/%.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

# Start the local server; open http://localhost:3000 afterwards.
run: $(BIN)
	./$(BIN) --port 3000

# Regenerate data/tasks.dat and data/history.dat with the sample dataset.
seed: $(BIN)
	./$(BIN) --seed

selftest: $(BIN)
	./$(BIN) --selftest

clean:
	rm -f $(BIN) backend/*.o
