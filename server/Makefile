CC = clang
CFLAGS = -std=c17 -Wall -Wextra -Wpedantic -O2 -I../common
LDFLAGS = $(shell pkg-config --libs libenet)
TARGET = ironcore_server
SRCS = main.c intel_broker.c combat_sim.c data_loader.c

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)
