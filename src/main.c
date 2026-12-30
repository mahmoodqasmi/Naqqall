
/*
 * Naqqall - USB Image Burning Application
 * copyright (c) 2026 Mahmood Shakir Qasmi
 * GTK 3
 *
 * Targets:
 *   Debian 13
 *   FreeBSD 15
 *   OpenBSD (device discovery not implemented)
 *
 * Window: 800 x 400 pixels, non-resizable.
 *
 * Image writing is NOT implemented.
 */

#include <gtk/gtk.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define WINDOW_WIDTH  800
#define WINDOW_HEIGHT 400
#define APP_NAME "Naqqall"


/* ============================================================
 * Data structures
 * ============================================================ */

typedef struct
{
    GtkWidget *window;
    GtkWidget *image_entry;
    GtkWidget *device_combo;
    GtkWidget *progress;
    GtkWidget *status;
    GtkWidget *burn_button;

} Naqqall;


typedef struct
{
    gchar *name;
    gchar *path;
    gchar *device;
    gchar *model;
    gchar *size;
    gchar *transport;

    gboolean is_usb;
    gboolean removable;

} NaqqallDevice;


/* ============================================================
 * Function declarations
 * ============================================================ */

GList *naqall_detect_devices(void);
GList *naqall_detect_linux_devices(void);
GList *naqall_detect_freebsd_devices(void);
GList *naqall_detect_openbsd_devices(void);

void naqall_device_free(gpointer data);
void naqall_device_list_free(GList *devices);
void naqall_test_devices(void);

void refresh_devices(GtkButton *button, gpointer user_data);


/* ============================================================
 * Status
 * ============================================================ */

static void
set_status(Naqqall *app, const gchar *message)
{
    gtk_label_set_text(
        GTK_LABEL(app->status),
                       message
    );
}


/* ============================================================
 * Device cleanup
 * ============================================================ */

void
naqall_device_free(gpointer data)
{
    NaqqallDevice *device = data;

    if (!device)
        return;

    g_free(device->name);
    g_free(device->path);
    g_free(device->device);
    g_free(device->model);
    g_free(device->size);
    g_free(device->transport);

    g_free(device);
}


void
naqall_device_list_free(GList *devices)
{
    g_list_free_full(devices, naqall_device_free);
}


/* ============================================================
 * Image selection
 * ============================================================ */

static void
select_image(GtkButton *button, gpointer data)
{
    (void)button;

    Naqqall *app = data;

    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Select Disk Image",
        GTK_WINDOW(app->window),
                                                    GTK_FILE_CHOOSER_ACTION_OPEN,
                                                    "_Cancel", GTK_RESPONSE_CANCEL,
                                                    "_Open", GTK_RESPONSE_ACCEPT,
                                                    NULL
    );

    GtkFileFilter *filter = gtk_file_filter_new();

    gtk_file_filter_set_name(filter, "Disk images");

    gtk_file_filter_add_pattern(filter, "*.img");
    gtk_file_filter_add_pattern(filter, "*.iso");
    gtk_file_filter_add_pattern(filter, "*.raw");
    gtk_file_filter_add_pattern(filter, "*.xz");

    gtk_file_chooser_add_filter(
        GTK_FILE_CHOOSER(dialog),
                                filter
    );

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT)
    {
        gchar *filename = gtk_file_chooser_get_filename(
            GTK_FILE_CHOOSER(dialog)
        );

        gtk_entry_set_text(
            GTK_ENTRY(app->image_entry),
                           filename
        );

        g_free(filename);

        set_status(app, "Image selected.");
    }

    gtk_widget_destroy(dialog);
}


/* ============================================================
 * Device dropdown population
 * ============================================================ */

static void
populate_device_combo(Naqqall *app)
{
    GtkComboBoxText *combo =
    GTK_COMBO_BOX_TEXT(app->device_combo);

    gtk_combo_box_text_remove_all(combo);

    GList *devices = naqall_detect_devices();

    for (GList *item = devices; item != NULL; item = item->next)
    {
        NaqqallDevice *device = item->data;

        if (!device || !device->path || !device->name)
            continue;

        /*
         * The ID is the actual device path.
         * The displayed text is the friendly device name.
         */

        gtk_combo_box_text_append(
            combo,
            device->path,
            device->name
        );
    }

    /*
     * Do not automatically select a disk.
     * Require an explicit user selection.
     */

    gtk_combo_box_set_active(
        GTK_COMBO_BOX(combo),
                             -1
    );

    if (devices == NULL)
        set_status(app, "No devices detected.");
    else
        set_status(app, "Select a destination device.");

    naqall_device_list_free(devices);
}


/* ============================================================
 * Refresh device list
 * ============================================================ */

void
refresh_devices(GtkButton *button, gpointer user_data)
{
    (void)button;

    Naqqall *app = user_data;

    populate_device_combo(app);
}


/* ============================================================
 * Image burning
 * ============================================================ */

static void
burn_image(GtkButton *button, gpointer data)
{
    (void)button;

    Naqqall *app = data;

    g_print("[DEBUG] burn_image() entered\n");
    fflush(stdout);

    const gchar *image = gtk_entry_get_text(
        GTK_ENTRY(app->image_entry)
    );

    const gchar *device = gtk_combo_box_get_active_id(
        GTK_COMBO_BOX(app->device_combo)
    );

    g_print("[DEBUG] Image: %s\n", image);
    g_print("[DEBUG] Device: %s\n",
            device ? device : "(NULL)");

    if (!image[0] || !device)
    {
        set_status(
            app,
            "Please select an image and destination device."
        );

        return;
    }

    GtkWidget *dialog = gtk_message_dialog_new(
        GTK_WINDOW(app->window),
                                               GTK_DIALOG_MODAL,
                                               GTK_MESSAGE_WARNING,
                                               GTK_BUTTONS_YES_NO,
                                               "WARNING: ALL DATA ON %s WILL BE DESTROYED!\n\n"
                                               "Image: %s\n\n"
                                               "Are you sure you want to continue?",
                                               device,
                                               image
    );

    g_print("[DEBUG] Showing confirmation dialog\n");

    gint response = gtk_dialog_run(GTK_DIALOG(dialog));

    g_print("[DEBUG] Dialog response: %d\n", response);

    gtk_widget_destroy(dialog);

    if (response == GTK_RESPONSE_YES)
    {
        //g_print("[DEBUG] YES response received!\n");

        set_status(
            app,
            "Image writing is not implemented."
        );

        GtkWidget *info = gtk_message_dialog_new(
            GTK_WINDOW(app->window),
                                                 GTK_DIALOG_MODAL,
                                                 GTK_MESSAGE_INFO,
                                                 GTK_BUTTONS_OK,
                                                 "Image writing is not implemented!"
        );

        gtk_dialog_run(GTK_DIALOG(info));
        gtk_widget_destroy(info);
    }
    else if (response == GTK_RESPONSE_NO)
    {
        g_print("[DEBUG] NO response received!\n");

        set_status(app, "Operation cancelled.");
    }
    else
    {
        g_print("[DEBUG] Unexpected response: %d\n", response);

        set_status(app, "Unexpected confirmation dialog response.");
    }

    //g_free(device);

    g_print("[DEBUG] burn_image() finished\n");
}


/* ============================================================
 * GTK CSS
 * ============================================================ */

static void
apply_css(void)
{
    /*    const char *css =
     *
     " window {"                 *
     " background-color: #20242b;"
     " color: #ffffff;"
     "}"

     "label {"
     " color: #eeeeee;"
     "}"

     "entry {"
     " background-color: #303640;"
     " color: #000000;"
     " border: 1px solid #48515d;"
     " padding: 9px;"
     " border-radius: 5px;"
     "}"

     "button {"
     " background-image: none;"
     " background-color: #e87524;"
     " color: #000000;"
     " border: 1px solid #f28c45;"
     " border-radius: 5px;"
     " padding: 9px 15px;"
     " box-shadow: none;"
     "}"

     "button:hover {"
     " background-image: none;"
     " background-color: #ff963f;"
     " color: #000000;"
     "}"

     "button:active {"
     " background-image: none;"
     " background-color: #c85d16;"
     " color: #000000;"
     "}"

     "button:disabled {"
     " background-image: none;"
     " background-color: #665044;"
     " color: #aaaaaa;"
     "}"

     "progressbar trough {"
     " background-color: #303640;"
     " min-height: 9px;"
     " border-radius: 5px;"
     "}"

     "progressbar progress {"
     " background-color: #19b5a5;"
     " border-radius: 5px;"
     "}";*/
    const gchar *css =
    "window { }"
    "label { }"
    "entry { }"
    "button { }"
    "button:hover { }"
    "button:active { }"
    "button:disabled { }"
    "progressbar trough { }"
    "progressbar progress { }";

    GtkCssProvider *provider = gtk_css_provider_new();

    GError *error = NULL;

    gtk_css_provider_load_from_data(
        provider,
        css,
        -1,
        &error
    );

    if (error)
    {
        g_warning("CSS loading failed: %s", error->message);
        g_clear_error(&error);
    }

    GdkScreen *screen = gdk_screen_get_default();

    if (screen)
    {
        gtk_style_context_add_provider_for_screen(
            screen,
            GTK_STYLE_PROVIDER(provider),
                                                  GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
        );
    }

    g_object_unref(provider);
}


/* ============================================================
 * Main application
 * ============================================================ */

int
main(int argc, char *argv[])
{
    gtk_init(&argc, &argv);

    Naqqall app = {0};

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);

    gtk_window_set_title(
        GTK_WINDOW(app.window),
                         APP_NAME " - USB Image Writer"
    );

    gtk_window_set_default_size(
        GTK_WINDOW(app.window),
                                WINDOW_WIDTH,
                                WINDOW_HEIGHT
    );

    gtk_widget_set_size_request(
        app.window,
        WINDOW_WIDTH,
        WINDOW_HEIGHT
    );

    gtk_window_set_resizable(
        GTK_WINDOW(app.window),
                             FALSE
    );

    gtk_window_set_position(
        GTK_WINDOW(app.window),
                            GTK_WIN_POS_CENTER
    );

    apply_css();

    g_signal_connect(
        app.window,
        "destroy",
        G_CALLBACK(gtk_main_quit),
                     NULL
    );

    /* Main container */

    GtkWidget *main_box = gtk_box_new(
        GTK_ORIENTATION_VERTICAL,
        15
    );

    gtk_container_set_border_width(
        GTK_CONTAINER(main_box),
                                   25
    );

    gtk_container_add(
        GTK_CONTAINER(app.window),
                      main_box
    );

    /* Header */

    GtkWidget *header = gtk_label_new(NULL);

    gtk_label_set_markup(
        GTK_LABEL(header),
                         "<span size='24000' weight='bold' "
                         "foreground='#19b5a5'>Naqqall</span>"
    );

    gtk_widget_set_halign(header, GTK_ALIGN_START);

    gtk_box_pack_start(
        GTK_BOX(main_box),
                       header,
                       FALSE,
                       FALSE,
                       0
    );

    /* Subtitle */

    GtkWidget *subtitle = gtk_label_new(
        "Flash operating system images to USB drives"
    );

    gtk_widget_set_halign(subtitle, GTK_ALIGN_START);

    gtk_box_pack_start(
        GTK_BOX(main_box),
                       subtitle,
                       FALSE,
                       FALSE,
                       0
    );

    /* Image selection */

    GtkWidget *image_row = gtk_box_new(
        GTK_ORIENTATION_HORIZONTAL,
        10
    );

    GtkWidget *image_label = gtk_label_new("IMAGE");

    gtk_widget_set_size_request(image_label, 90, -1);
    gtk_widget_set_halign(image_label, GTK_ALIGN_START);

    app.image_entry = gtk_entry_new();

    gtk_entry_set_placeholder_text(
        GTK_ENTRY(app.image_entry),
                                   "Select a disk image (.img, .iso, .raw, .xz)"
    );

    GtkWidget *image_button = gtk_button_new_with_label("Browse");

    g_signal_connect(
        image_button,
        "clicked",
        G_CALLBACK(select_image),
                     &app
    );

    gtk_box_pack_start(
        GTK_BOX(image_row),
                       image_label,
                       FALSE,
                       FALSE,
                       0
    );

    gtk_box_pack_start(
        GTK_BOX(image_row),
                       app.image_entry,
                       TRUE,
                       TRUE,
                       0
    );

    gtk_box_pack_start(
        GTK_BOX(image_row),
                       image_button,
                       FALSE,
                       FALSE,
                       0
    );

    gtk_box_pack_start(
        GTK_BOX(main_box),
                       image_row,
                       FALSE,
                       FALSE,
                       5
    );

    /* Device selection */

    GtkWidget *device_row = gtk_box_new(
        GTK_ORIENTATION_HORIZONTAL,
        10
    );

    GtkWidget *device_label = gtk_label_new("DEVICE");

    gtk_widget_set_size_request(device_label, 90, -1);
    gtk_widget_set_halign(device_label, GTK_ALIGN_START);

    app.device_combo = gtk_combo_box_text_new();

    gtk_widget_set_hexpand(app.device_combo, TRUE);

    GtkWidget *refresh_button = gtk_button_new_with_label("Refresh");

    g_signal_connect(
        refresh_button,
        "clicked",
        G_CALLBACK(refresh_devices),
                     &app
    );

    gtk_box_pack_start(
        GTK_BOX(device_row),
                       device_label,
                       FALSE,
                       FALSE,
                       0
    );

    gtk_box_pack_start(
        GTK_BOX(device_row),
                       app.device_combo,
                       TRUE,
                       TRUE,
                       0
    );

    gtk_box_pack_start(
        GTK_BOX(device_row),
                       refresh_button,
                       FALSE,
                       FALSE,
                       0
    );

    gtk_box_pack_start(
        GTK_BOX(main_box),
                       device_row,
                       FALSE,
                       FALSE,
                       5
    );

    /* Progress bar */

    app.progress = gtk_progress_bar_new();

    gtk_progress_bar_set_show_text(
        GTK_PROGRESS_BAR(app.progress),
                                   TRUE
    );

    gtk_progress_bar_set_text(
        GTK_PROGRESS_BAR(app.progress),
                              "Ready to flash"
    );

    gtk_box_pack_start(
        GTK_BOX(main_box),
                       app.progress,
                       FALSE,
                       FALSE,
                       10
    );

    /* Status */

    app.status = gtk_label_new(
        "Select an image and USB device to begin."
    );

    gtk_widget_set_halign(app.status, GTK_ALIGN_START);

    gtk_box_pack_start(
        GTK_BOX(main_box),
                       app.status,
                       FALSE,
                       FALSE,
                       0
    );

    /* Bottom controls */

    GtkWidget *bottom = gtk_box_new(
        GTK_ORIENTATION_HORIZONTAL,
        10
    );

    GtkWidget *spacer = gtk_label_new("");

    gtk_box_pack_start(
        GTK_BOX(bottom),
                       spacer,
                       TRUE,
                       TRUE,
                       0
    );

    app.burn_button = gtk_button_new_with_label("Flash Image");

    gtk_widget_set_size_request(
        app.burn_button,
        150,
        45
    );

    g_signal_connect(
        app.burn_button,
        "clicked",
        G_CALLBACK(burn_image),
                     &app
    );

    gtk_box_pack_start(
        GTK_BOX(bottom),
                       app.burn_button,
                       FALSE,
                       FALSE,
                       0
    );

    gtk_box_pack_start(
        GTK_BOX(main_box),
                       bottom,
                       FALSE,
                       FALSE,
                       5
    );

    /* Initial device discovery */

    populate_device_combo(&app);

    /* Display application */

    gtk_widget_show_all(app.window);

    gtk_main();

    return EXIT_SUCCESS;
}


/* ============================================================
 * Linux device discovery
 * ============================================================ */

#ifdef __linux__

GList *
naqall_detect_linux_devices(void)
{
    gchar *output = NULL;
    gchar *error = NULL;
    gint status = 0;

    GList *devices = NULL;

    const gchar *command =
    "lsblk -P -p -n -d -o NAME,TYPE,TRAN,SIZE,MODEL";

        if (!g_spawn_command_line_sync(
            command,
            &output,
            &error,
            &status,
            NULL))
        {
            g_warning(
                "Could not run lsblk: %s",
                error ? error : "unknown error"
            );

            g_free(error);
            return NULL;
        }

        g_free(error);

        if (status != 0 || !output)
        {
            g_warning("lsblk failed");
            g_free(output);
            return NULL;
        }

        gchar **lines = g_strsplit(output, "\n", -1);

        for (gint i = 0; lines[i] != NULL; i++)
        {
            gint argc = 0;
            gchar **argv = NULL;

            if (!lines[i][0])
                continue;

            if (!g_shell_parse_argv(
                lines[i],
                &argc,
                &argv,
                NULL))
            {
                continue;
            }

            gchar *path = NULL;
            gchar *type = NULL;
            gchar *transport = NULL;
            gchar *size = NULL;
            gchar *model = NULL;

            for (gint j = 0; j < argc; j++)
            {
                gchar *equals = strchr(argv[j], '=');

                if (!equals)
                    continue;

                *equals = '\0';

                const gchar *value = equals + 1;

                if (g_str_equal(argv[j], "NAME"))
                    path = g_strdup(value);
                else if (g_str_equal(argv[j], "TYPE"))
                    type = g_strdup(value);
                else if (g_str_equal(argv[j], "TRAN"))
                    transport = g_strdup(value);
                else if (g_str_equal(argv[j], "SIZE"))
                    size = g_strdup(value);
                else if (g_str_equal(argv[j], "MODEL"))
                    model = g_strdup(value);
            }

            /*
             * Only whole disks connected over USB.
             */

            if (path &&
                type &&
                g_str_equal(type, "disk") &&
                transport &&
                g_ascii_strcasecmp(transport, "usb") == 0)
            {
                NaqqallDevice *device = g_new0(
                    NaqqallDevice,
                    1
                );

                device->path = g_strdup(path);
                device->device = g_strdup(path);

                device->model = g_strdup(
                    model && model[0] ? model : "USB storage"
                );

                device->size = g_strdup(
                    size && size[0] ? size : "Unknown"
                );

                device->transport = g_strdup("USB");

                device->name = g_strdup_printf(
                    "%s (%s) - %s",
                                               device->model,
                                               device->size,
                                               device->path
                );

                device->is_usb = TRUE;

                devices = g_list_append(
                    devices,
                    device
                );
            }

            g_free(path);
            g_free(type);
            g_free(transport);
            g_free(size);
            g_free(model);

            g_strfreev(argv);
        }

        g_strfreev(lines);
        g_free(output);

        return devices;
}

#endif


/* ============================================================
 * FreeBSD device discovery
 * ============================================================ */

GList *
naqall_detect_freebsd_devices(void)
{
    #ifdef __FreeBSD__

    GList *devices = NULL;

    gchar *argv[] = {
        "geom",
        "disk",
        "list",
        NULL
    };

    gchar *output = NULL;
    GError *error = NULL;
    gint exit_status = 0;

    if (!g_spawn_sync(
        NULL,
        argv,
        NULL,
        G_SPAWN_SEARCH_PATH,
        NULL,
        NULL,
        &output,
        NULL,
        &exit_status,
        &error))
    {
        g_warning(
            "GEOM discovery failed: %s",
            error ? error->message : "Unknown error"
        );

        g_clear_error(&error);
        g_free(output);

        return NULL;
    }

    if (!g_spawn_check_wait_status(exit_status, &error))
    {
        g_warning(
            "GEOM returned an error: %s",
            error ? error->message : "Unknown error"
        );

        g_clear_error(&error);
        g_free(output);

        return NULL;
    }

    gchar **lines = g_strsplit(output, "\n", -1);

    gchar *name = NULL;
    gchar *model = NULL;
    gchar *size = NULL;

    for (gint i = 0; lines[i] != NULL; i++)
    {
        gchar *line = g_strstrip(lines[i]);

        if (g_str_has_prefix(line, "Geom name:"))
        {
            /*
             * Save the previous disk.
             */

            if (name)
            {
                NaqqallDevice *device = g_new0(
                    NaqqallDevice,
                    1
                );

                device->path = g_strdup_printf(
                    "/dev/%s",
                    name
                );

                device->device = g_strdup(device->path);

                device->model = g_strdup(
                    model ? model : name
                );

                device->size = g_strdup(
                    size ? size : "Unknown"
                );

                device->transport = g_strdup("Unknown");

                device->name = g_strdup_printf(
                    "%s (%s) - %s",
                                               device->model,
                                               device->size,
                                               device->path
                );

                /*
                 * GEOM does not establish USB attachment.
                 * Do not claim this is a USB device.
                 */

                device->is_usb = FALSE;
                device->removable = FALSE;

                devices = g_list_append(
                    devices,
                    device
                );
            }

            g_free(name);
            g_free(model);
            g_free(size);

            name = g_strdup(
                g_strstrip(line + strlen("Geom name:"))
            );

            model = NULL;
            size = NULL;
        }
        else if (g_str_has_prefix(line, "Mediasize:"))
        {
            gchar *value = g_strstrip(
                line + strlen("Mediasize:")
            );

            gchar *end = NULL;

            guint64 bytes = g_ascii_strtoull(
                value,
                &end,
                10
            );

            if (end != value)
            {
                g_free(size);
                size = g_format_size(bytes);
            }
        }
        else if (g_str_has_prefix(line, "descr:"))
        {
            g_free(model);

            model = g_strdup(
                g_strstrip(line + strlen("descr:"))
            );
        }
    }

    /*
     * Save the final disk.
     */

    if (name)
    {
        NaqqallDevice *device = g_new0(
            NaqqallDevice,
            1
        );

        device->path = g_strdup_printf(
            "/dev/%s",
            name
        );

        device->device = g_strdup(device->path);

        device->model = g_strdup(
            model ? model : name
        );

        device->size = g_strdup(
            size ? size : "Unknown"
        );

        device->transport = g_strdup("Unknown");

        device->name = g_strdup_printf(
            "%s (%s) - %s",
                                       device->model,
                                       device->size,
                                       device->path
        );

        device->is_usb = FALSE;
        device->removable = FALSE;

        devices = g_list_append(
            devices,
            device
        );
    }

    g_free(name);
    g_free(model);
    g_free(size);

    g_strfreev(lines);
    g_free(output);

    return devices;

    #else

    return NULL;

    #endif
}


/* ============================================================
 * OpenBSD device discovery
 * ============================================================ */

GList *
naqall_detect_openbsd_devices(void)
{
    #ifdef __OpenBSD__

    g_warning(
        "OpenBSD device discovery is not implemented yet."
    );

    #endif

    return NULL;
}


/* ============================================================
 * Platform device discovery dispatcher
 * ============================================================ */

GList *
naqall_detect_devices(void)
{
    #ifdef __linux__

    return naqall_detect_linux_devices();

    #elif defined(__FreeBSD__)

    return naqall_detect_freebsd_devices();

    #elif defined(__OpenBSD__)

    return naqall_detect_openbsd_devices();

    #else

    g_warning("Unsupported operating system.");
    return NULL;

    #endif
}


/* ============================================================
 * Device discovery test
 * ============================================================ */

void
naqall_test_devices(void)
{
    GList *devices = naqall_detect_devices();

    g_print(
        "\n%s - Detected Storage Devices\n",
        APP_NAME
    );

    g_print("----------------------------------\n");

    if (!devices)
    {
        g_print("No storage devices detected.\n");
        return;
    }

    for (GList *item = devices;
         item != NULL;
    item = item->next)
         {
             NaqqallDevice *device = item->data;

             g_print("Device:    %s\n", device->path);
             g_print("Model:     %s\n", device->model);
             g_print("Size:      %s\n", device->size);
             g_print("Transport: %s\n", device->transport);
             g_print("USB:       %s\n",
                     device->is_usb ? "Yes" : "Unknown/No");
             g_print("----------------------------------\n");
         }

         naqall_device_list_free(devices);
}
