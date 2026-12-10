CC = clang
CFLAGS = -std=c17 -Wall -Wextra -Wpedantic -O2 -I../common
SRCS = main.c intel_broker.c combat_sim.c field_ops.c data_loader.c db_driver.c hangar_manager.c logger.c movement_validator.c scenario_loader.c
TARGET = ironcore_server

ifeq ($(DB),postgres)
    CFLAGS += -DUSE_POSTGRES $(shell pkg-config --cflags libpq)
    LDFLAGS = -lenet $(shell pkg-config --libs libpq) -lm
else
    LDFLAGS = -lenet -lsqlite3 -lm
endif

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)

.PHONY: all clean
