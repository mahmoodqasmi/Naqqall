
CC       = cc
TARGET   = naqqall
SOURCE   = src/main.c

PKG_CONFIG = pkg-config
GTK_CFLAGS != $(PKG_CONFIG) --cflags gtk+-3.0
GTK_LIBS   != $(PKG_CONFIG) --libs gtk+-3.0
OS_LDFLAGS != [ "$$(uname -s)" = "FreeBSD" ] && echo "-ldevinfo" || true

CFLAGS  = -Wall -Wextra -O2 $(GTK_CFLAGS)
LDFLAGS = $(GTK_LIBS) $(OS_LDFLAGS)

all: $(TARGET)

$(TARGET): $(SOURCE)
	$(CC) $(CFLAGS) $(SOURCE) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)

install: $(TARGET)
	install -d $(DESTDIR)/usr/local/bin
	install -m 755 $(TARGET) $(DESTDIR)/usr/local/bin/$(TARGET)

.PHONY: all clean install
