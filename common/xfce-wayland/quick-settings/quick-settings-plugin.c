/*
 * quick-settings-plugin.c — Plugin nativo de xfce4-panel (API 2.0, GTK3)
 * Píldora dinámica estilo GNOME/Xfce (Red + Bluetooth + Volumen + Batería),
 * 100 % guiada por eventos (D-Bus UPower/NetworkManager/BlueZ + pactl subscribe).
 * Clic izquierdo: toggle de xfce-quick-settings.
 * Rueda: volumen ±5 %. Clic central: silenciar.
 */

#include <gtk/gtk.h>
#include <gio/gio.h>
#include <libxfce4panel/libxfce4panel.h>
#include <math.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>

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
    GFileMonitor *sock_mon;
    char *sock_path;
    guint vol_debounce_id;
    guint nm_debounce_id;
    guint bt_debounce_id;
} QSPlugin;

static void spawn_bg(const char *const argv[]) {
    g_spawn_async(NULL, (gchar **)argv, NULL,
                  G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                  NULL, NULL, NULL, NULL);
}

static char *run_sync_out(const char *const argv[]) {
    gchar *out = NULL;
    gint status = 0;
    if (g_spawn_sync(NULL, (gchar **)argv, NULL,
                     G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
                     NULL, NULL, &out, NULL, &status, NULL)) {
        if (status == 0 && out) {
            return g_strstrip(out);
        }
        g_free(out);
    }
    return NULL;
}

/* --- Volumen (wpctl / pactl) --- */

static gboolean update_volume_cb(gpointer data) {
    QSPlugin *qs = (QSPlugin *)data;
    qs->vol_debounce_id = 0;

    const char *const vol_argv[] = {"wpctl", "get-volume", "@DEFAULT_AUDIO_SINK@", NULL};
    char *vout = run_sync_out(vol_argv);
    double vol = 0.0;
    gboolean muted = FALSE;
    if (vout) {
        if (strstr(vout, "[MUTED]") != NULL)
            muted = TRUE;
        char *p = strstr(vout, "Volume:");
        if (p)
            vol = g_ascii_strtod(p + 7, NULL);
        g_free(vout);
    }

    const char *const sink_argv[] = {"pactl", "get-default-sink", NULL};
    char *sout = run_sync_out(sink_argv);
    gboolean is_head = FALSE;
    if (sout) {
        char *low = g_ascii_strdown(sout, -1);
        if (strstr(low, "bluez") || strstr(low, "head"))
            is_head = TRUE;
        g_free(low);
        g_free(sout);
    }

    const char *icon = "audio-volume-high-symbolic";
    if (muted || vol <= 0.001) {
        icon = "audio-volume-muted-symbolic";
    } else if (is_head) {
        icon = "audio-headphones-symbolic";
    } else if (vol < 0.35) {
        icon = "audio-volume-low-symbolic";
    } else if (vol < 0.70) {
        icon = "audio-volume-medium-symbolic";
    }

    gtk_image_set_from_icon_name(GTK_IMAGE(qs->ico_vol), icon, GTK_ICON_SIZE_MENU);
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

    /* Esperar a que pipewire-pulse haya creado su socket antes de lanzar pactl subscribe */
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

        if (state >= 60) { /* NM_STATE_CONNECTED_SITE / GLOBAL */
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

static void sync_open_state(QSPlugin *qs) {
    if (!qs->sock_path)
        return;
    gboolean open = g_file_test(qs->sock_path, G_FILE_TEST_EXISTS);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(qs->button), open);
}

static void on_sock_changed(GFileMonitor *mon, GFile *file, GFile *other,
                            GFileMonitorEvent ev, gpointer data) {
    (void)mon; (void)file; (void)other; (void)ev;
    sync_open_state((QSPlugin *)data);
}

/* --- Interacción del botón --- */

static gboolean on_button_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    QSPlugin *qs = (QSPlugin *)data;
    if (ev->button == 1) {
        const char *home = g_get_home_dir();
        char *local_bin = g_build_filename(home, ".local", "bin", "xfce-quick-settings", NULL);
        if (g_file_test(local_bin, G_FILE_TEST_IS_EXECUTABLE)) {
            const char *const argv[] = {local_bin, NULL};
            spawn_bg(argv);
        } else {
            const char *const argv[] = {"xfce-quick-settings", NULL};
            spawn_bg(argv);
        }
        g_free(local_bin);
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

    if (qs->vol_debounce_id) g_source_remove(qs->vol_debounce_id);
    if (qs->nm_debounce_id) g_source_remove(qs->nm_debounce_id);
    if (qs->bt_debounce_id) g_source_remove(qs->bt_debounce_id);
    if (qs->pactl_retry_id) g_source_remove(qs->pactl_retry_id);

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
    if (qs->sock_mon) {
        g_file_monitor_cancel(qs->sock_mon);
        g_object_unref(qs->sock_mon);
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

    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,
        ".qs-panel-pill { padding: 0; }\n"
        ".qs-panel-bat { font-family: \"JetBrainsMono NFM Blocks\"; font-weight: bold; font-size: 10pt; }\n",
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
        GFile *sf = g_file_new_for_path(qs->sock_path);
        qs->sock_mon = g_file_monitor_file(sf, G_FILE_MONITOR_NONE, NULL, NULL);
        if (qs->sock_mon)
            g_signal_connect(qs->sock_mon, "changed", G_CALLBACK(on_sock_changed), qs);
        g_object_unref(sf);
        sync_open_state(qs);
    }
}

XFCE_PANEL_PLUGIN_REGISTER(qs_construct)
