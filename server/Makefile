CC = clang
CFLAGS = -std=c17 -Wall -Wextra -Wpedantic -O2 -I../common
LDFLAGS = $(shell pkg-config --libs libenet) -lsqlite3 -lm

SRCS = main.c intel_broker.c combat_sim.c field_ops.c data_loader.c db_driver.c hangar_manager.c logger.c movement_validator.c scenario_loader.c
TARGET = ironcore_server

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)

.PHONY: all clean
