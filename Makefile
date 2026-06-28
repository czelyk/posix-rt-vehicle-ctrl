# Makefile für Embedded RT Vehicle Control Project

CC = gcc
CFLAGS = -Wall -Wextra -O2 -D_POSIX_C_SOURCE=200809L
LDFLAGS = -lpthread

TARGET = track_driver
SRCS = track_driver.c drive_policy.c
OBJS = $(SRCS:.c=.o)

DOC_SRC = projekt_bericht.md
DOC_PDF = projekt_bericht.pdf

.PHONY: all doc run clean

all: $(TARGET) doc

# Linker-Schritt: Fügt die .o Dateien zur endgültigen Binary zusammen
$(TARGET): $(OBJS)
	$(CC) $(OBJS) $(LDFLAGS) -o $@

# Compiler-Schritt: Kompiliert .c zu .o
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Header-Abhängigkeiten explizit angeben
track_driver.o: drive_policy.h
drive_policy.o: drive_policy.h

# Dokumentations-Generierung via Pandoc
doc: $(DOC_PDF)

$(DOC_PDF): $(DOC_SRC)
	pandoc $< -o $@ \
		-s --toc --number-sections \
		-V lang=de-DE \
		-V breakurl -V hyphens=URL -V colorlinks \
		-V geometry=a4paper,left=3cm,right=2cm,top=2cm,bottom=2cm

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET) $(OBJS) $(DOC_PDF)