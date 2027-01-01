.POSIX:

CC         = cc
PKG_CONFIG = pkg-config
GLIB_RES   = glib-compile-resources

TARGET     = naqqall
SOURCE     = src/main.c
RES_XML    = naqqall.gresource.xml
RES_C      = src/resources.c
ICON       = images/icon.png

CFLAGS     = -Wall -Wextra -O2
LDFLAGS    =

all: $(TARGET)

$(RES_C): $(RES_XML) $(ICON)
	$(GLIB_RES) $(RES_XML) --target=$(RES_C) --generate-source

$(TARGET): $(SOURCE) $(RES_C)
	$(CC) $(CFLAGS) `$(PKG_CONFIG) --cflags gtk+-3.0` $(SOURCE) $(RES_C) -o $(TARGET) `$(PKG_CONFIG) --libs gtk+-3.0` $(LDFLAGS)

clean:
	rm -f $(TARGET) $(RES_C)

install: $(TARGET)
	mkdir -p $(DESTDIR)/usr/local/bin
	cp $(TARGET) $(DESTDIR)/usr/local/bin/$(TARGET)
	chmod 755 $(DESTDIR)/usr/local/bin/$(TARGET)
