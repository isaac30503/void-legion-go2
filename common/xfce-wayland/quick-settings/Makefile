CC ?= gcc
CFLAGS := -O2 -Wall -Wextra -fPIC $(shell pkg-config --cflags libxfce4panel-2.0 gtk+-3.0 gio-2.0)
LDFLAGS := -shared $(shell pkg-config --libs libxfce4panel-2.0 gtk+-3.0 gio-2.0) -lm

TARGET := libquicksettings.so

all: $(TARGET)

$(TARGET): quick-settings-plugin.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

install: $(TARGET)
	install -Dm755 $(TARGET) /usr/lib/xfce4/panel/plugins/$(TARGET)
	install -Dm644 quick-settings.desktop /usr/share/xfce4/panel/plugins/quick-settings.desktop

clean:
	rm -f $(TARGET)

.PHONY: all install clean
