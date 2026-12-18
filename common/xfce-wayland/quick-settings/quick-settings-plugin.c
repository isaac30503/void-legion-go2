/*
 * quick-settings-plugin.c — Plugin nativo de xfce4-panel (API 2.0, GTK3)
 * Píldora dinámica estilo GNOME/Xfce (Red + Bluetooth + Volumen + Batería),
 * 100 % guiada por eventos (D-Bus UPower/NetworkManager/BlueZ + pactl subscribe).
 * Clic izquierdo: toggle instantáneo vía socket Unix a xfce-quick-settings --daemon.
 * Rueda: volumen ±5 %. Clic central: silenciar.
 */

#include <errno.h>
#include <fcntl.h>
#include <gtk/gtk.h>
#include <gio/gio.h>
#include <libxfce4panel/libxfce4panel.h>
#include <math.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

typedef struct {
    XfcePanelPlugin *plugin;
    GtkWidget *button;
    GtkWidget *box;

    GtkWidget *ico_net;
    GtkWidget *ico_bt;
    GtkWidget *ico_vol;
    GtkWidget *ico_bat;
    GtkWidget *lbl_bat;
    GtkWidget *ico_pwr;

    GDBusConnection *sys_bus;
    guint sub_upower;
    guint sub_nm;
    guint sub_bt;
    guint sub_dbus_owner;

    GPid pactl_pid;
    GIOChannel *pactl_ch;
    guint pactl_watch;
    GFileMonitor *pulse_mon;
    guint pactl_retry_id;

    /* Canal AF_UNIX único con xfce-quick-settings --daemon */
    char *sock_path;
    int daemon_fd;
    GIOChannel *daemon_ch;
    guint daemon_watch;
    guint prewarm_idle_id;

    guint vol_debounce_id;
    guint nm_debounce_id;
    guint bt_debounce_id;

    /* Estado entero cacheado para empujarlo en "toggle {...}" (inmune a LC_NUMERIC) */
    gboolean alive;
    int wifi_on;
    int bt_on;
    int bt_conn;
    int vol_pct;
    int muted;
    int is_head;
} QSPlugin;

static void spawn_bg(const char *const argv[]) {
    g_spawn_async(NULL, (gchar **)argv, NULL,
                  G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                  NULL, NULL, NULL, NULL);
}

static void spawn_quick_settings(gboolean daemon_only) {
    const char *home = g_get_home_dir();
    char *local_bin = g_build_filename(home, ".local", "bin", "xfce-quick-settings", NULL);
    const char *prog = g_file_test(local_bin, G_FILE_TEST_IS_EXECUTABLE) ? local_bin : "xfce-quick-settings";

    gchar **envp = g_get_environ();
    envp = g_environ_setenv(envp, "MALLOC_ARENA_MAX", "2", TRUE);
    envp = g_environ_setenv(envp, "MALLOC_TRIM_THRESHOLD_", "65536", TRUE);

    const char *argv_daemon[] = {prog, "--daemon", NULL};
    const char *argv_show[]   = {prog, NULL};
    g_spawn_async(NULL,
                  (gchar **)(daemon_only ? argv_daemon : argv_show),
                  envp,
                  G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                  NULL, NULL, NULL, NULL);

    g_strfreev(envp);
    g_free(local_bin);
}

/* --- Canal AF_UNIX único con el daemon --- */

static void disconnect_daemon(QSPlugin *qs) {
    if (qs->daemon_watch) {
        g_source_remove(qs->daemon_watch);
        qs->daemon_watch = 0;
    }
    if (qs->daemon_ch) {
        g_io_channel_unref(qs->daemon_ch);
        qs->daemon_ch = NULL;
        qs->daemon_fd = -1;
    } else if (qs->daemon_fd >= 0) {
        close(qs->daemon_fd);
        qs->daemon_fd = -1;
    }
    if (qs->alive && qs->button) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(qs->button), FALSE);
    }
}

static gboolean on_daemon_io(GIOChannel *source, GIOCondition cond, gpointer data) {
    QSPlugin *qs = (QSPlugin *)data;
    if (cond & (G_IO_HUP | G_IO_ERR | G_IO_NVAL)) {
        disconnect_daemon(qs);
        return G_SOURCE_REMOVE;
    }
    for (;;) {
        gchar *line = NULL;
        gsize len = 0;
        GIOStatus st = g_io_channel_read_line(source, &line, &len, NULL, NULL);
        if (st == G_IO_STATUS_NORMAL && line) {
            if (line[0] == '1') {
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(qs->button), TRUE);
            } else if (line[0] == '0') {
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(qs->button), FALSE);
            }
            g_free(line);
        } else if (st == G_IO_STATUS_AGAIN) {
            break;
        } else {
            g_free(line);
            disconnect_daemon(qs);
            return G_SOURCE_REMOVE;
        }
    }
    return G_SOURCE_CONTINUE;
}

static gboolean send_all_fd(int fd, const char *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = send(fd, buf + off, len - off, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return FALSE;
        }
        if (n == 0)
            return FALSE;
        off += (size_t)n;
    }
    return TRUE;
}

static gboolean connect_daemon(QSPlugin *qs) {
    if (qs->daemon_fd >= 0)
        return TRUE;
    if (!qs->sock_path || !*qs->sock_path)
        return FALSE;

    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return FALSE;

    struct timeval tv = {.tv_sec = 0, .tv_usec = 150000};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(qs->sock_path) >= sizeof(addr.sun_path)) {
        close(fd);
        return FALSE;
    }
    strncpy(addr.sun_path, qs->sock_path, sizeof(addr.sun_path) - 1);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return FALSE;
    }

    if (!send_all_fd(fd, "subscribe\n", 10)) {
        close(fd);
        return FALSE;
    }

    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0)
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    qs->daemon_fd = fd;
    qs->daemon_ch = g_io_channel_unix_new(fd);
    g_io_channel_set_close_on_unref(qs->daemon_ch, TRUE);
    g_io_channel_set_encoding(qs->daemon_ch, NULL, NULL);
    g_io_channel_set_flags(qs->daemon_ch, G_IO_FLAG_NONBLOCK, NULL);
    qs->daemon_watch = g_io_add_watch(qs->daemon_ch, G_IO_IN | G_IO_HUP | G_IO_ERR,
                                      on_daemon_io, qs);
    return TRUE;
}

static gboolean prewarm_daemon_idle(gpointer data) {
    QSPlugin *qs = (QSPlugin *)data;
    qs->prewarm_idle_id = 0;
    if (!qs->alive)
        return G_SOURCE_REMOVE;
    if (!connect_daemon(qs)) {
        spawn_quick_settings(TRUE);
    }
    return G_SOURCE_REMOVE;
}

/* --- Volumen asíncrono (wpctl / pactl sin bloquear xfce4-panel) --- */

static void apply_volume_icon(QSPlugin *qs) {
    if (!qs->alive || !qs->ico_vol)
        return;
    const char *icon = "audio-volume-high-symbolic";
    if (qs->muted || qs->vol_pct <= 0) {
        icon = "audio-volume-muted-symbolic";
    } else if (qs->is_head) {
        icon = "audio-headphones-symbolic";
    } else if (qs->vol_pct < 35) {
        icon = "audio-volume-low-symbolic";
    } else if (qs->vol_pct < 70) {
        icon = "audio-volume-medium-symbolic";
    }
    gtk_image_set_from_icon_name(GTK_IMAGE(qs->ico_vol), icon, GTK_ICON_SIZE_MENU);
}

static void on_wpctl_done(GObject *src, GAsyncResult *res, gpointer data) {
    QSPlugin *qs = (QSPlugin *)data;
    gchar *out = NULL;
    if (g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &out, NULL, NULL) && out) {
        if (qs->alive) {
            qs->muted = (strstr(out, "[MUTED]") != NULL) ? 1 : 0;
            char *p = strstr(out, "Volume:");
            if (p) {
                double vol = g_ascii_strtod(p + 7, NULL);
                if (vol < 0.0) vol = 0.0;
                if (vol > 1.5) vol = 1.5;
                qs->vol_pct = (int)lround(vol * 100.0);
            }
            apply_volume_icon(qs);
        }
        g_free(out);
    }
}

static void on_pactl_sink_done(GObject *src, GAsyncResult *res, gpointer data) {
    QSPlugin *qs = (QSPlugin *)data;
    gchar *out = NULL;
    if (g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &out, NULL, NULL) && out) {
        if (qs->alive) {
            char *low = g_ascii_strdown(out, -1);
            qs->is_head = (strstr(low, "bluez") || strstr(low, "head")) ? 1 : 0;
            g_free(low);
            apply_volume_icon(qs);
        }
        g_free(out);
    }
}

static gboolean update_volume_cb(gpointer data) {
    QSPlugin *qs = (QSPlugin *)data;
    qs->vol_debounce_id = 0;

    GSubprocess *p_vol = g_subprocess_new(
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE,
        NULL, "wpctl", "get-volume", "@DEFAULT_AUDIO_SINK@", NULL);
    if (p_vol) {
        g_subprocess_communicate_utf8_async(p_vol, NULL, NULL, on_wpctl_done, qs);
        g_object_unref(p_vol);
    }

    GSubprocess *p_sink = g_subprocess_new(
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE,
        NULL, "pactl", "get-default-sink", NULL);
    if (p_sink) {
        g_subprocess_communicate_utf8_async(p_sink, NULL, NULL, on_pactl_sink_done, qs);
        g_object_unref(p_sink);
    }

    return G_SOURCE_REMOVE;
}

static void schedule_volume_update(QSPlugin *qs) {
    if (qs->vol_debounce_id)
        g_source_remove(qs->vol_debounce_id);
    qs->vol_debounce_id = g_timeout_add(80, update_volume_cb, qs);
}

static void start_pactl_watch(QSPlugin *qs);

static gboolean retry_pactl_cb(gpointer data) {
    QSPlugin *qs = (QSPlugin *)data;
    qs->pactl_retry_id = 0;
    if (qs->pactl_watch == 0) {
        start_pactl_watch(qs);
    }
    return G_SOURCE_REMOVE;
}

static void schedule_pactl_retry(QSPlugin *qs) {
    if (qs->pactl_watch == 0 && qs->pactl_retry_id == 0) {
        qs->pactl_retry_id = g_timeout_add_seconds(1, retry_pactl_cb, qs);
    }
}

static gboolean on_pactl_line(GIOChannel *source, GIOCondition cond, gpointer data) {
    QSPlugin *qs = (QSPlugin *)data;
    if (cond & (G_IO_HUP | G_IO_ERR | G_IO_NVAL)) {
        qs->pactl_watch = 0;
        if (qs->pactl_ch) {
            g_io_channel_unref(qs->pactl_ch);
            qs->pactl_ch = NULL;
        }
        if (qs->pactl_pid > 0) {
            g_spawn_close_pid(qs->pactl_pid);
            qs->pactl_pid = 0;
        }
        schedule_pactl_retry(qs);
        return G_SOURCE_REMOVE;
    }
    gchar *line = NULL;
    gsize len = 0;
    if (g_io_channel_read_line(source, &line, &len, NULL, NULL) == G_IO_STATUS_NORMAL && line) {
        if (strstr(line, "sink") || strstr(line, "server")) {
            schedule_volume_update(qs);
        }
        g_free(line);
    }
    return G_SOURCE_CONTINUE;
}

static void start_pactl_watch(QSPlugin *qs) {
    if (qs->pactl_watch != 0)
        return;

    const char *rdir = g_get_user_runtime_dir();
    if (rdir && *rdir) {
        char *psock = g_build_filename(rdir, "pulse", "native", NULL);
        gboolean ready = g_file_test(psock, G_FILE_TEST_EXISTS);
        g_free(psock);
        if (!ready) {
            schedule_pactl_retry(qs);
            return;
        }
    }

    const char *const argv[] = {"pactl", "subscribe", NULL};
    gint out_fd = -1;
    if (g_spawn_async_with_pipes(NULL, (gchar **)argv, NULL,
                                 G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
                                 NULL, NULL, &qs->pactl_pid, NULL, &out_fd, NULL, NULL)) {
        qs->pactl_ch = g_io_channel_unix_new(out_fd);
        g_io_channel_set_close_on_unref(qs->pactl_ch, TRUE);
        g_io_channel_set_flags(qs->pactl_ch, G_IO_FLAG_NONBLOCK, NULL);
        qs->pactl_watch = g_io_add_watch(qs->pactl_ch, G_IO_IN | G_IO_HUP | G_IO_ERR,
                                         on_pactl_line, qs);
        schedule_volume_update(qs);
    } else {
        schedule_pactl_retry(qs);
    }
}

static void on_pulse_dir_changed(GFileMonitor *mon, GFile *file, GFile *other,
                                 GFileMonitorEvent ev, gpointer data) {
    (void)mon; (void)file; (void)other;
    if (ev == G_FILE_MONITOR_EVENT_CREATED) {
        QSPlugin *qs = (QSPlugin *)data;
        if (qs->pactl_watch == 0)
            start_pactl_watch(qs);
        else
            schedule_volume_update(qs);
    }
}

/* --- Batería (UPower DisplayDevice vía D-Bus) --- */

static void update_battery(QSPlugin *qs) {
    if (!qs->sys_bus)
        return;

    GVariant *res = g_dbus_connection_call_sync(
        qs->sys_bus,
        "org.freedesktop.UPower",
        "/org/freedesktop/UPower/devices/DisplayDevice",
        "org.freedesktop.DBus.Properties",
        "GetAll",
        g_variant_new("(s)", "org.freedesktop.UPower.Device"),
        G_VARIANT_TYPE("(a{sv})"),
        G_DBUS_CALL_FLAGS_NONE,
        500, NULL, NULL);

    if (!res) {
        gtk_widget_hide(qs->ico_bat);
        gtk_widget_hide(qs->lbl_bat);
        return;
    }

    GVariant *dict = g_variant_get_child_value(res, 0);
    gboolean present = FALSE;
    gdouble pct = 0.0;
    const gchar *icon = "battery-good-symbolic";

    GVariant *v_pres = g_variant_lookup_value(dict, "IsPresent", G_VARIANT_TYPE_BOOLEAN);
    if (v_pres) {
        present = g_variant_get_boolean(v_pres);
        g_variant_unref(v_pres);
    }
    GVariant *v_pct = g_variant_lookup_value(dict, "Percentage", G_VARIANT_TYPE_DOUBLE);
    if (v_pct) {
        pct = g_variant_get_double(v_pct);
        g_variant_unref(v_pct);
    }
    GVariant *v_ico = g_variant_lookup_value(dict, "IconName", G_VARIANT_TYPE_STRING);
    if (v_ico) {
        const gchar *s = g_variant_get_string(v_ico, NULL);
        if (s && *s)
            icon = s;
    }

    if (present) {
        gchar *txt = g_strdup_printf("%d%%", (int)lround(pct));
        gtk_image_set_from_icon_name(GTK_IMAGE(qs->ico_bat), icon, GTK_ICON_SIZE_MENU);
        gtk_label_set_text(GTK_LABEL(qs->lbl_bat), txt);
        gtk_widget_show(qs->ico_bat);
        gtk_widget_show(qs->lbl_bat);
        g_free(txt);
    } else {
        gtk_widget_hide(qs->ico_bat);
        gtk_widget_hide(qs->lbl_bat);
    }

    if (v_ico)
        g_variant_unref(v_ico);
    g_variant_unref(dict);
    g_variant_unref(res);
}

static void on_upower_signal(GDBusConnection *conn, const gchar *sender,
                             const gchar *path, const gchar *iface,
                             const gchar *sig, GVariant *params, gpointer data) {
    (void)conn; (void)sender; (void)path; (void)iface; (void)sig; (void)params;
    update_battery((QSPlugin *)data);
}

/* --- Red (NetworkManager vía D-Bus) --- */

static gboolean update_network_cb(gpointer data) {
    QSPlugin *qs = (QSPlugin *)data;
    qs->nm_debounce_id = 0;
    if (!qs->sys_bus)
        return G_SOURCE_REMOVE;

    GVariant *res = g_dbus_connection_call_sync(
        qs->sys_bus,
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager",
        "org.freedesktop.DBus.Properties",
        "GetAll",
        g_variant_new("(s)", "org.freedesktop.NetworkManager"),
        G_VARIANT_TYPE("(a{sv})"),
        G_DBUS_CALL_FLAGS_NONE,
        500, NULL, NULL);

    const char *icon = "network-offline-symbolic";
    if (res) {
        GVariant *dict = g_variant_get_child_value(res, 0);
        guint32 state = 0;
        gboolean wifi_en = FALSE;
        const gchar *ptype = "";

        GVariant *v_st = g_variant_lookup_value(dict, "State", G_VARIANT_TYPE_UINT32);
        if (v_st) { state = g_variant_get_uint32(v_st); g_variant_unref(v_st); }
        GVariant *v_wf = g_variant_lookup_value(dict, "WirelessEnabled", G_VARIANT_TYPE_BOOLEAN);
        if (v_wf) { wifi_en = g_variant_get_boolean(v_wf); g_variant_unref(v_wf); }
        GVariant *v_pt = g_variant_lookup_value(dict, "PrimaryConnectionType", G_VARIANT_TYPE_STRING);
        if (v_pt) { ptype = g_variant_get_string(v_pt, NULL); }

        qs->wifi_on = wifi_en ? 1 : 0;

        if (state >= 60) {
            if (strstr(ptype, "wireless"))
                icon = "network-wireless-symbolic";
            else if (strstr(ptype, "ethernet"))
                icon = "network-wired-symbolic";
            else
                icon = "network-transmit-receive-symbolic";
        } else if (wifi_en) {
            icon = "network-wireless-acquiring-symbolic";
        } else {
            icon = "network-wireless-offline-symbolic";
        }

        if (v_pt) g_variant_unref(v_pt);
        g_variant_unref(dict);
        g_variant_unref(res);
    }

    gtk_image_set_from_icon_name(GTK_IMAGE(qs->ico_net), icon, GTK_ICON_SIZE_MENU);
    return G_SOURCE_REMOVE;
}

static void on_nm_signal(GDBusConnection *conn, const gchar *sender,
                         const gchar *path, const gchar *iface,
                         const gchar *sig, GVariant *params, gpointer data) {
    (void)conn; (void)sender; (void)path; (void)iface; (void)sig; (void)params;
    QSPlugin *qs = (QSPlugin *)data;
    if (qs->nm_debounce_id)
        g_source_remove(qs->nm_debounce_id);
    qs->nm_debounce_id = g_timeout_add(120, update_network_cb, qs);
}

/* --- Bluetooth (BlueZ vía D-Bus) --- */

static gboolean update_bt_cb(gpointer data) {
    QSPlugin *qs = (QSPlugin *)data;
    qs->bt_debounce_id = 0;
    if (!qs->sys_bus)
        return G_SOURCE_REMOVE;

    GVariant *res = g_dbus_connection_call_sync(
        qs->sys_bus,
        "org.bluez",
        "/",
        "org.freedesktop.DBus.ObjectManager",
        "GetManagedObjects",
        NULL,
        G_VARIANT_TYPE("(a{oa{sa{sv}}})"),
        G_DBUS_CALL_FLAGS_NONE,
        500, NULL, NULL);

    gboolean powered = FALSE;
    gboolean any_connected = FALSE;
    if (res) {
        GVariant *objs = g_variant_get_child_value(res, 0);
        GVariantIter iter;
        const gchar *obj_path;
        GVariant *ifaces;
        g_variant_iter_init(&iter, objs);
        while (g_variant_iter_next(&iter, "{&o@a{sa{sv}}}", &obj_path, &ifaces)) {
            GVariant *ad = g_variant_lookup_value(ifaces, "org.bluez.Adapter1", G_VARIANT_TYPE("a{sv}"));
            if (ad) {
                GVariant *vp = g_variant_lookup_value(ad, "Powered", G_VARIANT_TYPE_BOOLEAN);
                if (vp) {
                    if (g_variant_get_boolean(vp)) powered = TRUE;
                    g_variant_unref(vp);
                }
                g_variant_unref(ad);
            }
            GVariant *dev = g_variant_lookup_value(ifaces, "org.bluez.Device1", G_VARIANT_TYPE("a{sv}"));
            if (dev) {
                GVariant *vc = g_variant_lookup_value(dev, "Connected", G_VARIANT_TYPE_BOOLEAN);
                if (vc) {
                    if (g_variant_get_boolean(vc)) any_connected = TRUE;
                    g_variant_unref(vc);
                }
                g_variant_unref(dev);
            }
            g_variant_unref(ifaces);
        }
        g_variant_unref(objs);
        g_variant_unref(res);
    }

    qs->bt_on = powered ? 1 : 0;
    qs->bt_conn = any_connected ? 1 : 0;

    if (powered) {
        const char *bt_ico = any_connected ? "bluetooth-paired-symbolic" : "bluetooth-active-symbolic";
        gtk_image_set_from_icon_name(GTK_IMAGE(qs->ico_bt), bt_ico, GTK_ICON_SIZE_MENU);
        gtk_widget_set_opacity(qs->ico_bt, 1.0);
        gtk_widget_show(qs->ico_bt);
    } else {
        gtk_widget_hide(qs->ico_bt);
    }
    return G_SOURCE_REMOVE;
}

static void on_bt_signal(GDBusConnection *conn, const gchar *sender,
                         const gchar *path, const gchar *iface,
                         const gchar *sig, GVariant *params, gpointer data) {
    (void)conn; (void)sender; (void)path; (void)iface; (void)sig; (void)params;
    QSPlugin *qs = (QSPlugin *)data;
    if (qs->bt_debounce_id)
        g_source_remove(qs->bt_debounce_id);
    qs->bt_debounce_id = g_timeout_add(120, update_bt_cb, qs);
}

static void on_dbus_owner_changed(GDBusConnection *conn, const gchar *sender,
                                  const gchar *path, const gchar *iface,
                                  const gchar *sig, GVariant *params, gpointer data) {
    (void)conn; (void)sender; (void)path; (void)iface; (void)sig;
    const gchar *name = NULL, *old_o = NULL, *new_o = NULL;
    g_variant_get(params, "(&s&s&s)", &name, &old_o, &new_o);
    if (!name || !new_o || !*new_o)
        return;
    QSPlugin *qs = (QSPlugin *)data;
    if (g_strcmp0(name, "org.bluez") == 0) {
        on_bt_signal(NULL, NULL, NULL, NULL, NULL, NULL, qs);
    } else if (g_strcmp0(name, "org.freedesktop.NetworkManager") == 0) {
        on_nm_signal(NULL, NULL, NULL, NULL, NULL, NULL, qs);
    } else if (g_strcmp0(name, "org.freedesktop.UPower") == 0) {
        update_battery(qs);
    }
}

/* --- Interacción del botón --- */

static gboolean on_button_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    QSPlugin *qs = (QSPlugin *)data;
    if (ev->button == 1) {
        if (connect_daemon(qs)) {
            char msg[160];
            int n = g_snprintf(
                msg, sizeof(msg),
                "toggle {\"wifi_on\":%d,\"bt_on\":%d,\"bt_conn\":%d,\"vol_pct\":%d,\"muted\":%d,\"is_head\":%d}\n",
                qs->wifi_on, qs->bt_on, qs->bt_conn, qs->vol_pct, qs->muted, qs->is_head);
            if (n > 0 && send_all_fd(qs->daemon_fd, msg, (size_t)n)) {
                return TRUE;
            }
            disconnect_daemon(qs);
        }
        /* Fallback autorrecuperable si el daemon no estaba activo */
        spawn_quick_settings(FALSE);
        return TRUE;
    }
    if (ev->button == 2) {
        const char *const argv[] = {"wpctl", "set-mute", "@DEFAULT_AUDIO_SINK@", "toggle", NULL};
        spawn_bg(argv);
        schedule_volume_update(qs);
        return TRUE;
    }
    return FALSE; /* Clic derecho pasa al menú contextual de xfce4-panel */
}

static gboolean on_scroll(GtkWidget *w, GdkEventScroll *ev, gpointer data) {
    (void)w;
    QSPlugin *qs = (QSPlugin *)data;
    if (ev->direction == GDK_SCROLL_UP) {
        const char *const argv[] = {"wpctl", "set-volume", "-l", "1.0", "@DEFAULT_AUDIO_SINK@", "5%+", NULL};
        spawn_bg(argv);
        schedule_volume_update(qs);
        return TRUE;
    } else if (ev->direction == GDK_SCROLL_DOWN) {
        const char *const argv[] = {"wpctl", "set-volume", "@DEFAULT_AUDIO_SINK@", "5%-", NULL};
        spawn_bg(argv);
        schedule_volume_update(qs);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_size_changed(XfcePanelPlugin *plugin, gint size, gpointer data) {
    (void)plugin;
    QSPlugin *qs = (QSPlugin *)data;
    gtk_widget_set_size_request(qs->button, -1, size);
    return TRUE;
}

static void on_free_data(XfcePanelPlugin *plugin, gpointer data) {
    (void)plugin;
    QSPlugin *qs = (QSPlugin *)data;
    qs->alive = FALSE;

    if (qs->prewarm_idle_id) g_source_remove(qs->prewarm_idle_id);
    if (qs->vol_debounce_id) g_source_remove(qs->vol_debounce_id);
    if (qs->nm_debounce_id) g_source_remove(qs->nm_debounce_id);
    if (qs->bt_debounce_id) g_source_remove(qs->bt_debounce_id);
    if (qs->pactl_retry_id) g_source_remove(qs->pactl_retry_id);

    disconnect_daemon(qs);

    if (qs->sys_bus) {
        if (qs->sub_upower) g_dbus_connection_signal_unsubscribe(qs->sys_bus, qs->sub_upower);
        if (qs->sub_nm) g_dbus_connection_signal_unsubscribe(qs->sys_bus, qs->sub_nm);
        if (qs->sub_bt) g_dbus_connection_signal_unsubscribe(qs->sys_bus, qs->sub_bt);
        if (qs->sub_dbus_owner) g_dbus_connection_signal_unsubscribe(qs->sys_bus, qs->sub_dbus_owner);
        g_object_unref(qs->sys_bus);
    }

    if (qs->pactl_watch) g_source_remove(qs->pactl_watch);
    if (qs->pactl_ch) g_io_channel_unref(qs->pactl_ch);
    if (qs->pulse_mon) {
        g_file_monitor_cancel(qs->pulse_mon);
        g_object_unref(qs->pulse_mon);
    }
    g_free(qs->sock_path);
    if (qs->pactl_pid > 0) {
        kill(qs->pactl_pid, SIGTERM);
        g_spawn_close_pid(qs->pactl_pid);
    }

    g_slice_free(QSPlugin, qs);
}

static void qs_construct(XfcePanelPlugin *plugin) {
    QSPlugin *qs = g_slice_new0(QSPlugin);
    qs->plugin = plugin;
    qs->daemon_fd = -1;
    qs->alive = TRUE;

    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,
        ".qs-panel-pill { padding: 0; }\n"
        ".qs-panel-bat { font-family: \"JetBrainsMono NFM Blocks\"; font-weight: bold; font-size: 10pt; }\n"
        "window.background:not(#XfcePanelWindow):not(.dialog) { background-color: transparent; }\n",
        -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    qs->button = xfce_panel_create_toggle_button();
    gtk_style_context_add_class(gtk_widget_get_style_context(qs->button), "qs-panel-pill");
    gtk_widget_add_events(qs->button, GDK_SCROLL_MASK | GDK_BUTTON_PRESS_MASK);
    g_signal_connect(qs->button, "button-press-event", G_CALLBACK(on_button_press), qs);
    g_signal_connect(qs->button, "scroll-event", G_CALLBACK(on_scroll), qs);

    qs->box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(qs->box, 5);
    gtk_widget_set_margin_end(qs->box, 5);
    gtk_container_add(GTK_CONTAINER(qs->button), qs->box);

    qs->ico_net = gtk_image_new_from_icon_name("network-wireless-symbolic", GTK_ICON_SIZE_MENU);
    qs->ico_bt  = gtk_image_new_from_icon_name("bluetooth-active-symbolic", GTK_ICON_SIZE_MENU);
    qs->ico_vol = gtk_image_new_from_icon_name("audio-volume-high-symbolic", GTK_ICON_SIZE_MENU);
    qs->ico_bat = gtk_image_new_from_icon_name("battery-good-symbolic", GTK_ICON_SIZE_MENU);
    qs->lbl_bat = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(qs->lbl_bat), "qs-panel-bat");
    qs->ico_pwr = gtk_image_new_from_icon_name("system-shutdown-symbolic", GTK_ICON_SIZE_MENU);

    gtk_box_pack_start(GTK_BOX(qs->box), qs->ico_net, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(qs->box), qs->ico_bt,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(qs->box), qs->ico_vol, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(qs->box), qs->ico_bat, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(qs->box), qs->lbl_bat, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(qs->box), qs->ico_pwr, FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(plugin), qs->button);
    xfce_panel_plugin_add_action_widget(plugin, qs->button);
    gtk_widget_show_all(qs->button);

    g_signal_connect(plugin, "size-changed", G_CALLBACK(on_size_changed), qs);
    g_signal_connect(plugin, "free-data", G_CALLBACK(on_free_data), qs);

    /* Suscripciones guiadas por eventos */
    qs->sys_bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, NULL);
    if (qs->sys_bus) {
        qs->sub_upower = g_dbus_connection_signal_subscribe(
            qs->sys_bus, "org.freedesktop.UPower", "org.freedesktop.DBus.Properties",
            "PropertiesChanged", "/org/freedesktop/UPower/devices/DisplayDevice",
            NULL, G_DBUS_SIGNAL_FLAGS_NONE, on_upower_signal, qs, NULL);

        qs->sub_nm = g_dbus_connection_signal_subscribe(
            qs->sys_bus, "org.freedesktop.NetworkManager", "org.freedesktop.DBus.Properties",
            "PropertiesChanged", "/org/freedesktop/NetworkManager",
            NULL, G_DBUS_SIGNAL_FLAGS_NONE, on_nm_signal, qs, NULL);

        qs->sub_bt = g_dbus_connection_signal_subscribe(
            qs->sys_bus, "org.bluez", "org.freedesktop.DBus.Properties",
            "PropertiesChanged", NULL,
            NULL, G_DBUS_SIGNAL_FLAGS_NONE, on_bt_signal, qs, NULL);

        qs->sub_dbus_owner = g_dbus_connection_signal_subscribe(
            qs->sys_bus, "org.freedesktop.DBus", "org.freedesktop.DBus",
            "NameOwnerChanged", "/org/freedesktop/DBus",
            NULL, G_DBUS_SIGNAL_FLAGS_NONE, on_dbus_owner_changed, qs, NULL);
    }

    update_battery(qs);
    update_network_cb(qs);
    update_bt_cb(qs);
    update_volume_cb(qs);
    start_pactl_watch(qs);

    /* Vigilar el socket de pipewire-pulse por si arranca después del panel o se reinicia */
    const char *rdir = g_get_user_runtime_dir();
    if (rdir && *rdir) {
        char *psock = g_build_filename(rdir, "pulse", "native", NULL);
        GFile *pf = g_file_new_for_path(psock);
        qs->pulse_mon = g_file_monitor_file(pf, G_FILE_MONITOR_NONE, NULL, NULL);
        if (qs->pulse_mon)
            g_signal_connect(qs->pulse_mon, "changed", G_CALLBACK(on_pulse_dir_changed), qs);
        g_object_unref(pf);
        g_free(psock);

        qs->sock_path = g_build_filename(rdir, "xfce-quick-settings.sock", NULL);
        /* Pre-calentar daemon en baja prioridad para no frenar el arranque de la sesión */
        qs->prewarm_idle_id = g_idle_add_full(G_PRIORITY_LOW, prewarm_daemon_idle, qs, NULL);
    }
}

XFCE_PANEL_PLUGIN_REGISTER(qs_construct)
