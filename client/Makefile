CC = clang
CFLAGS = -std=c17 -Wall -Wextra -Wpedantic -O2 -I../common -I/usr/local/include
LDFLAGS = -L/usr/local/lib -lenet -lraylib -lGL -lm -lpthread -ldl -lrt -lX11

SRCS = main.c tank_control.c net_client.c render_board.c render_hangar.c config_loader.c render_3d.c
TARGET = ironcore_client

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)

.PHONY: all clean
