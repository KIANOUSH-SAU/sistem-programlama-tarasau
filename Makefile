# Makefile -- tarsau (sıkıştırmasız arşivleme programı)
#
# Kullanım:
#   make          -> tarsau çalıştırılabilir dosyasını derler
#   make clean    -> üretilen dosyaları siler

CC      = gcc
CFLAGS  = -Wall -Wextra
TARGET  = tarsau
SRC     = tarsau.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET) *.o

.PHONY: all clean
