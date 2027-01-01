/***********************************************************\
######################## MIT License ########################
######### Copyright (c) 2026 Mahmood Shakir Qasmi ###########

Permission is hereby granted, free of charge, to any person
obtaining a copy of this software and associated documentation
files (the "Software"), to deal in the Software without
restriction, including without limitation the rights to use,
copy, modify, merge, publish, distribute, sublicense, and/or
sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following
conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT.
\***********************************************************/

#include <gtk/gtk.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include <glib/gstdio.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>


#ifdef __linux__
#include <linux/fs.h>
#endif

#ifdef __FreeBSD__
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/ioccom.h>
#include <sys/ioctl.h>
#include <sys/disk.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <cam/cam.h>
#include <cam/cam_ccb.h>
#include <cam/scsi/scsi_all.h>
#include <cam/scsi/scsi_pass.h>
#include <camlib.h>
#include <sys/types.h>
#include <sys/sysctl.h>
#endif


#define WINDOW_WIDTH  800
#define WINDOW_HEIGHT 400
#define APP_NAME "Naqqall"


/* ============================================================
 * Data structures
 * ============================================================ */

typedef struct {
    GtkWidget *window;
    GtkWidget *image_entry;
    GtkWidget *device_combo;
    GtkWidget *progress;
    GtkWidget *status;
    GtkWidget *burn_button;
    GtkWidget *simulate_check;
} Naqqall;


typedef struct{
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

static gboolean naqall_get_image_size(const gchar *path, guint64 *size, GError **error);
static gboolean naqall_get_device_size(const gchar *path, guint64 *size, GError **error);
static void naqall_ensure_root(int argc, char *argv[]);
static gchar *naqall_get_self_path(const char *argv0);

/* ============================================================
 * Status
 * ============================================================ */

static void
set_status(Naqqall *app, const gchar *message){
    gtk_label_set_text(
        GTK_LABEL(app->status),
                       message
    );
}


/* ============================================================
 * Device cleanup
 * ============================================================ */

void
naqall_device_free(gpointer data){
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
naqall_device_list_free(GList *devices){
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

    if (gtk_dialog_run(GTK_DIALOG(dialog)) ==
        GTK_RESPONSE_ACCEPT)
    {
        gchar *filename =
        gtk_file_chooser_get_filename(
            GTK_FILE_CHOOSER(dialog)
        );

        gtk_entry_set_text(
            GTK_ENTRY(app->image_entry),
                           filename
        );

        if (g_file_test(filename, G_FILE_TEST_IS_REGULAR) &&
            g_access(filename, R_OK) == 0)
        {
            gtk_widget_set_sensitive(
                app->device_combo,
                TRUE
            );

            set_status(app, "Image selected.");
        }
        else
        {
            gtk_widget_set_sensitive(
                app->device_combo,
                FALSE
            );

            gtk_entry_set_text(
                GTK_ENTRY(app->image_entry),
                               ""
            );

            set_status(app, "Cannot read selected image.");
        }

        g_free(filename);
    }

    gtk_widget_destroy(dialog);
}


/* ============================================================
 * Device dropdown population
 * ============================================================ */

static void
populate_device_combo(Naqqall *app){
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
refresh_devices(GtkButton *button, gpointer user_data){
    (void)button;

    Naqqall *app = user_data;

    populate_device_combo(app);
}


/* ============================================================
 * Image burning
 * ============================================================ */

//SIMULATED
typedef struct {
    Naqqall *app;
    guint64 image_size;
    guint step;
    guint total_steps;
} SimTask;

static gboolean
on_sim_tick(gpointer user_data)
{
    SimTask *sim = user_data;
    sim->step++;

    gdouble fraction = CLAMP((gdouble)sim->step / (gdouble)sim->total_steps, 0.0, 1.0);
    gdouble pct = fraction * 100.0;
    guint64 simulated_written = (guint64)(fraction * (gdouble)sim->image_size);

    gchar *written_str = g_format_size(simulated_written);
    gchar *total_str = g_format_size(sim->image_size);

    gchar *status = g_strdup_printf(
        "Simulating image writing... %.0f%% (%s / %s)",
                                    pct,
                                    written_str,
                                    total_str
    );
    set_status(sim->app, status);

    gchar *prog_text = g_strdup_printf("Simulating: %.0f%%", pct);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(sim->app->progress), fraction);
    gtk_progress_bar_set_text(GTK_PROGRESS_BAR(sim->app->progress), prog_text);

    g_free(prog_text);
    g_free(status);
    g_free(written_str);
    g_free(total_str);

    if (sim->step >= sim->total_steps) {
        gtk_widget_set_sensitive(sim->app->burn_button, TRUE);
        set_status(sim->app, "Simulation completed successfully.");
        gtk_progress_bar_set_text(GTK_PROGRESS_BAR(sim->app->progress), "Simulation Completed (100%)");

        GtkWidget *info = gtk_message_dialog_new(
            GTK_WINDOW(sim->app->window),
                                                 GTK_DIALOG_MODAL,
                                                 GTK_MESSAGE_INFO,
                                                 GTK_BUTTONS_OK,
                                                 "Simulation completed successfully!\n\n"
                                                 "No data was written to the USB device."
        );

        gtk_dialog_run(GTK_DIALOG(info));
        gtk_widget_destroy(info);

        g_free(sim);
        return G_SOURCE_REMOVE;
    }

    return G_SOURCE_CONTINUE;
}

//ACTUAL

typedef struct {
    Naqqall *app;
    gchar *device;
    guint64 image_size;
    GIOChannel *stderr_chan;
    guint stderr_watch_id;
} BurnTask;

static gboolean
on_dd_stderr(GIOChannel *source, GIOCondition cond, gpointer user_data)
{
    BurnTask *task = user_data;

    if (cond & G_IO_IN) {
        char buf[256];
        gsize bytes_read = 0;
        GIOStatus st = g_io_channel_read_chars(source, buf, sizeof(buf) - 1, &bytes_read, NULL);

        if (st == G_IO_STATUS_NORMAL && bytes_read > 0) {
            buf[bytes_read] = '\0';

            /* dd status=progress outputs lines starting with "<bytes> bytes ..." */
            char *p = buf;
            while (*p == '\r' || *p == '\n' || *p == ' ')
                p++;

            char *end = NULL;
            guint64 written = g_ascii_strtoull(p, &end, 10);

            if (end != p && written > 0 && task->image_size > 0) {
                gdouble fraction = CLAMP((gdouble)written / (gdouble)task->image_size, 0.0, 1.0);
                gdouble pct = fraction * 100.0;
                gchar *written_str = g_format_size(written);
                gchar *total_str = g_format_size(task->image_size);

                gchar *status = g_strdup_printf(
                    "Writing image... %.0f%% (%s / %s)",
                                                pct,
                                                written_str,
                                                total_str
                );
                set_status(task->app, status);

                gchar *prog_text = g_strdup_printf("%.0f%%", pct);
                gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(task->app->progress), fraction);
                gtk_progress_bar_set_text(GTK_PROGRESS_BAR(task->app->progress), prog_text);

                g_free(prog_text);
                g_free(status);
                g_free(written_str);
                g_free(total_str);
            }
        }
    }

    if (cond & (G_IO_HUP | G_IO_ERR | G_IO_NVAL)) {
        task->stderr_watch_id = 0;
        return FALSE;
    }

    return TRUE;
}

static void
on_dd_finished(GPid pid, gint wait_status, gpointer user_data)
{
    BurnTask *task = user_data;
    g_spawn_close_pid(pid);

    if (task->stderr_watch_id > 0)
        g_source_remove(task->stderr_watch_id);
    if (task->stderr_chan)
        g_io_channel_unref(task->stderr_chan);

    gtk_widget_set_sensitive(task->app->burn_button, TRUE);

    if (WIFEXITED(wait_status) && WEXITSTATUS(wait_status) == 0) {
        sync();
        g_print("[DEBUG] Image writing completed successfully.\n");
        set_status(task->app, "Image writing completed successfully.");

        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(task->app->progress), 1.0);
        gtk_progress_bar_set_text(GTK_PROGRESS_BAR(task->app->progress), "Completed (100%)");

        GtkWidget *info = gtk_message_dialog_new(
            GTK_WINDOW(task->app->window),
                                                 GTK_DIALOG_MODAL,
                                                 GTK_MESSAGE_INFO,
                                                 GTK_BUTTONS_OK,
                                                 "Image successfully written to:\n%s",
                                                 task->device
        );
        gtk_dialog_run(GTK_DIALOG(info));
        gtk_widget_destroy(info);
    } else {
        g_print("[ERROR] dd failed. Exit status: %d\n", wait_status);
        set_status(task->app, "Image writing failed.");

        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(task->app->progress), 0.0);
        gtk_progress_bar_set_text(GTK_PROGRESS_BAR(task->app->progress), "Failed");

        GtkWidget *info = gtk_message_dialog_new(
            GTK_WINDOW(task->app->window),
                                                 GTK_DIALOG_MODAL,
                                                 GTK_MESSAGE_ERROR,
                                                 GTK_BUTTONS_OK,
                                                 "Image writing failed!\n\n"
                                                 "Please check the image and destination device."
        );
        gtk_dialog_run(GTK_DIALOG(info));
        gtk_widget_destroy(info);
    }

    g_free(task->device);
    g_free(task);
}



static void
burn_image(GtkButton *button, gpointer data){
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



    /* ========================================================
     * Check image and destination capacity
     * ======================================================== */

    guint64 image_size = 0;
    guint64 device_size = 0;

    GError *size_error = NULL;

    if (!naqall_get_image_size(
        image,
        &image_size,
        &size_error))
    {
        set_status(app, "Cannot read image size.");

        GtkWidget *info = gtk_message_dialog_new(
            GTK_WINDOW(app->window),
                                                 GTK_DIALOG_MODAL,
                                                 GTK_MESSAGE_ERROR,
                                                 GTK_BUTTONS_OK,
                                                 "%s",
                                                 size_error->message
        );

        gtk_dialog_run(GTK_DIALOG(info));
        gtk_widget_destroy(info);

        g_clear_error(&size_error);

        return;
    }

    if (!naqall_get_device_size(
        device,
        &device_size,
        &size_error))
    {
        set_status(app, "Cannot determine device capacity.");

        GtkWidget *info = gtk_message_dialog_new(
            GTK_WINDOW(app->window),
                                                 GTK_DIALOG_MODAL,
                                                 GTK_MESSAGE_ERROR,
                                                 GTK_BUTTONS_OK,
                                                 "%s",
                                                 size_error->message
        );

        gtk_dialog_run(GTK_DIALOG(info));
        gtk_widget_destroy(info);

        g_clear_error(&size_error);

        return;
    }

    if (image_size > device_size)
    {
        gchar *image_str = g_format_size(image_size);
        gchar *device_str = g_format_size(device_size);

        set_status(app, "Image is too large for destination.");

        GtkWidget *info = gtk_message_dialog_new(
            GTK_WINDOW(app->window),
                                                 GTK_DIALOG_MODAL,
                                                 GTK_MESSAGE_ERROR,
                                                 GTK_BUTTONS_OK,
                                                 "The selected image is too large!\n\n"
                                                 "Image size: %s\n"
                                                 "Device capacity: %s\n\n"
                                                 "Please select a larger USB device.",
                                                 image_str,
                                                 device_str
        );

        gtk_dialog_run(GTK_DIALOG(info));
        gtk_widget_destroy(info);

        g_free(image_str);
        g_free(device_str);

        return;
    }

    g_print("[DEBUG] Image size: %" G_GUINT64_FORMAT "\n",
            image_size);

    g_print("[DEBUG] Device capacity: %" G_GUINT64_FORMAT "\n",
            device_size);

    /* ========================================================
     * Confirmation dialog
     * ======================================================== */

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

    if (response == GTK_RESPONSE_YES){

        /* Check simulation mode */

        gboolean simulate_only = gtk_toggle_button_get_active(
            GTK_TOGGLE_BUTTON(app->simulate_check)
        );

        if (simulate_only){

            /* ================================================
             * Simulation mode (animated non-blocking)
             * ================================================ */

            g_print("[DEBUG] Simulation mode enabled.\n");

            while (gtk_events_pending())
                gtk_main_iteration();

            gtk_widget_set_sensitive(app->burn_button, FALSE);

            set_status(app, "Simulating image writing... 0%");
            gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->progress), 0.0);
            gtk_progress_bar_set_text(GTK_PROGRESS_BAR(app->progress), "Simulating: 0%");

            SimTask *sim = g_new0(SimTask, 1);
            sim->app = app;
            sim->image_size = image_size;
            sim->step = 0;
            sim->total_steps = 25; /* 25 ticks * 80ms = ~2 seconds total */

            g_timeout_add(80, on_sim_tick, sim);
        }
        else{

            /* ================================================
             * Actual image writing (non-blocking)
             * ================================================ */

            g_print("[DEBUG] Starting image writing...\n");

            gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->progress), 0.0);
            gtk_progress_bar_set_text(GTK_PROGRESS_BAR(app->progress), "0%");

            /* Flush pending UI events so the confirmation dialog disappears immediately */
            while (gtk_events_pending())
                gtk_main_iteration();

            set_status(app, "Writing image to USB device... 0%");

            gtk_widget_set_sensitive(app->burn_button, FALSE);

            gchar *argv[] =
            {
                "dd",
                g_strdup_printf("if=%s", image),
                g_strdup_printf("of=%s", device),
                "bs=4M",
                "status=progress",
                NULL
            };

            GPid child_pid = 0;
            gint stderr_fd = -1;
            GError *error = NULL;

            gboolean success = g_spawn_async_with_pipes(
                NULL,
                argv,
                NULL,
                G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD,
                NULL,
                NULL,
                &child_pid,
                NULL,
                NULL,
                &stderr_fd,
                &error
            );

            g_free(argv[1]);
            g_free(argv[2]);

            if (!success){

                gtk_widget_set_sensitive(app->burn_button, TRUE);

                g_print("[ERROR] Failed to execute dd: %s\n",
                        error->message);

                set_status(app, "Failed to start image writing.");

                GtkWidget *info = gtk_message_dialog_new(
                    GTK_WINDOW(app->window),
                                                         GTK_DIALOG_MODAL,
                                                         GTK_MESSAGE_ERROR,
                                                         GTK_BUTTONS_OK,
                                                         "Failed to start image writing:\n%s",
                                                         error->message
                );

                gtk_dialog_run(GTK_DIALOG(info));
                gtk_widget_destroy(info);

                g_error_free(error);
            }
            else{

                BurnTask *task = g_new0(BurnTask, 1);
                task->app = app;
                task->device = g_strdup(device);
                task->image_size = image_size;

                task->stderr_chan = g_io_channel_unix_new(stderr_fd);
                g_io_channel_set_encoding(task->stderr_chan, NULL, NULL);
                g_io_channel_set_buffered(task->stderr_chan, FALSE);
                g_io_channel_set_close_on_unref(task->stderr_chan, TRUE);

                task->stderr_watch_id = g_io_add_watch(
                    task->stderr_chan,
                    G_IO_IN | G_IO_HUP | G_IO_ERR,
                    on_dd_stderr,
                    task
                );

                g_child_watch_add(child_pid, on_dd_finished, task);
            }
        }
    }
    else if (response == GTK_RESPONSE_NO){

        g_print("[DEBUG] NO response received!\n");

        set_status(app, "Operation cancelled.");

    }
    else{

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
apply_css(void){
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
    // On second thought, let's just stick with system colours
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

    if (error){
        g_warning("CSS loading failed: %s", error->message);
        g_clear_error(&error);
    }

    GdkScreen *screen = gdk_screen_get_default();

    if (screen){
        gtk_style_context_add_provider_for_screen(
            screen,
            GTK_STYLE_PROVIDER(provider),
                                                  GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
        );
    }

    g_object_unref(provider);
}


/* ============================================================
 * About dialog
 * ============================================================ */

static void
show_about(GtkWidget *widget G_GNUC_UNUSED, gpointer data)
{
    GtkWidget *dialog = gtk_about_dialog_new();

    gtk_about_dialog_set_program_name(
        GTK_ABOUT_DIALOG(dialog),
                                      "Naqqall"
    );

    gtk_about_dialog_set_version(
        GTK_ABOUT_DIALOG(dialog),
                                 "1.0"
    );

    gtk_about_dialog_set_comments(
        GTK_ABOUT_DIALOG(dialog),
                                  "A simple USB image writer written in GTK\naimed at FreeBSD/GhostBSD."
    );

    gtk_about_dialog_set_copyright(
        GTK_ABOUT_DIALOG(dialog),
                                   "Designed and written by Mahmood Shakir Qasmi\nCopyright (c) 2026 Mahmood Shakir Qasmi\nLicensed under the MIT License.\nKindy retain this original attribution in all future versions."
    );

    /*gtk_about_dialog_set_website(
        GTK_ABOUT_DIALOG(dialog),
                                 "https://noneatthistime.com"
    );*/

    /*gtk_about_dialog_set_logo_icon_name(
        GTK_ABOUT_DIALOG(dialog),
                                        "drive-removable-media"
    );*/



    GError *err = NULL;

    /* About Dialog Icon */
    GdkPixbuf *original_logo = gdk_pixbuf_new_from_resource(
        "/org/naqqall/images/icon.png",
        &err
    );
    if (!original_logo) {
        g_print("ICON LOAD ERROR: %s\n", err->message);
        g_error_free(err);
    }

    GdkPixbuf *about_logo = NULL;
    ////END DIALOG ICON

    if (original_logo) {
        about_logo = gdk_pixbuf_scale_simple(
            original_logo,
            100,
            100,
            GDK_INTERP_BILINEAR
        );

        g_object_unref(original_logo);
    }

    if (about_logo) {
        gtk_about_dialog_set_logo(
            GTK_ABOUT_DIALOG(dialog),
                                  about_logo
        );

        g_object_unref(about_logo);
    }

    gtk_window_set_transient_for(
        GTK_WINDOW(dialog),
                                 GTK_WINDOW(data)
    );

    gtk_window_set_modal(
        GTK_WINDOW(dialog),
                         TRUE
    );

    gtk_dialog_run(GTK_DIALOG(dialog));

    gtk_widget_destroy(dialog);
}





/* ============================================================
 * Main application
 * ============================================================ */

int
main(int argc, char *argv[]){
    naqall_ensure_root(argc, argv);
    gtk_init(&argc, &argv);

    Naqqall app = {0};

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);

    //Debug Code
    /*GError *error = NULL;

    gboolean loaded = gtk_window_set_icon_from_file(
        GTK_WINDOW(app.window),
                                                    "images/icon.png",
                                                    &error
    );

    if (loaded) {
        g_print("SUCCESS: Application icon loaded!\n");
    } else {
        g_print("ICON ERROR: %s\n", error->message);
        g_error_free(error);
    }*/

    /* Application icon */
    GError *icon_error = NULL;

    GdkPixbuf *app_icon = gdk_pixbuf_new_from_resource(
        "/org/naqqall/images/icon.png",
        &icon_error
    );

    if (app_icon) {
        gtk_window_set_icon(
            GTK_WINDOW(app.window),
                            app_icon
        );

        g_object_unref(app_icon);
    } else {
        g_warning("Unable to load application icon: %s",
                  icon_error->message);

        g_error_free(icon_error);
    }
    ////End Application icon////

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

    /* Disabled until an image is selected. */
    gtk_widget_set_sensitive(app.device_combo, FALSE);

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

    /* Simulation checkbox */

    app.simulate_check = gtk_check_button_new_with_label(
        "Simulate Only"
    );


    ////IMPORTANT - MAYBE WE NEED TO ENABLE SIMULATION MODE BY DEFAULT??
    /* Disabled by default so real writes run unless user opts into dry-run. */
    gtk_toggle_button_set_active(
        GTK_TOGGLE_BUTTON(app.simulate_check),
                                 FALSE
    );

    gtk_widget_set_halign(
        app.simulate_check,
        GTK_ALIGN_START
    );

    gtk_box_pack_start(
        GTK_BOX(main_box),
                       app.simulate_check,
                       FALSE,
                       FALSE,
                       0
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


    /* About button */

    GtkWidget *about_button = gtk_button_new_with_label(
        "About"
    );

    g_signal_connect(
        about_button,
        "clicked",
        G_CALLBACK(show_about),
                     app.window
    );

    gtk_box_pack_start(
        GTK_BOX(bottom),
                       about_button,
                       FALSE,
                       FALSE,
                       0
    );
    ///End Bottom Controls///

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
naqall_detect_linux_devices(void){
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

#ifdef __FreeBSD__

/*
 * Check whether a CAM path belongs to a USB mass-storage SIM.
 */
static gboolean
naqall_freebsd_is_umass_path(int xpt_fd, path_id_t path_id)
{
    union ccb ccb;
    memset(&ccb, 0, sizeof(ccb));

    ccb.ccb_h.func_code = XPT_PATH_INQ;
    ccb.ccb_h.path_id = path_id;

    if (ioctl(xpt_fd, CAMIOCOMMAND, &ccb) < 0)
        return FALSE;

    if ((ccb.ccb_h.status & CAM_STATUS_MASK) != CAM_REQ_CMP)
        return FALSE;

    /* USB mass storage SIMs identify as "umass-sim" */
    return g_str_has_prefix(ccb.cpi.dev_name, "umass-sim");
}

/*
 * Main FreeBSD device discovery function.
 */
GList *
naqall_detect_freebsd_devices(void)
{
    GList *devices = NULL;
    int xpt_fd = open(XPT_DEVICE, O_RDWR);
    if (xpt_fd < 0) {
        g_warning("Could not open %s (check permissions on /dev/xpt0)", XPT_DEVICE);
        return NULL;
    }

    union ccb ccb;
    memset(&ccb, 0, sizeof(ccb));

    ccb.ccb_h.func_code = XPT_DEV_MATCH;
    ccb.ccb_h.path_id = CAM_XPT_PATH_ID;
    ccb.ccb_h.target_id = CAM_TARGET_WILDCARD;
    ccb.ccb_h.target_lun = CAM_LUN_WILDCARD;

    /* Match only "da" peripherals */
    struct dev_match_pattern pattern;
    memset(&pattern, 0, sizeof(pattern));
    pattern.type = DEV_MATCH_PERIPH;
    g_strlcpy(pattern.pattern.periph_pattern.periph_name, "da", DEV_IDLEN);
    pattern.pattern.periph_pattern.flags = PERIPH_MATCH_NAME;

    ccb.cdm.num_patterns = 1;
    ccb.cdm.pattern_buf_len = sizeof(pattern);
    ccb.cdm.patterns = &pattern;

    const size_t max_matches = 64;
    struct dev_match_result *matches = g_new0(struct dev_match_result, max_matches);
    ccb.cdm.match_buf_len = sizeof(struct dev_match_result) * max_matches;
    ccb.cdm.matches = matches;

    do {
        if (ioctl(xpt_fd, CAMIOCOMMAND, &ccb) < 0 ||
            (ccb.ccb_h.status & CAM_STATUS_MASK) != CAM_REQ_CMP) {
            break;
            }

            for (u_int32_t i = 0; i < ccb.cdm.num_matches; i++) {
                if (matches[i].type != DEV_MATCH_PERIPH)
                    continue;

                struct periph_match_result *p = &matches[i].result.periph_result;

                if (!naqall_freebsd_is_umass_path(xpt_fd, p->path_id))
                    continue;

                gchar *dev_name = g_strdup_printf("%s%u", p->periph_name, p->unit_number);
                gchar *path = g_strdup_printf("/dev/%s", dev_name);
                gchar *size = g_strdup("Unknown");

                int fd = open(path, O_RDONLY | O_NONBLOCK);
                if (fd >= 0) {
                    off_t media_size = 0;
                    if (ioctl(fd, DIOCGMEDIASIZE, &media_size) == 0 && media_size > 0) {
                        g_free(size);
                        size = g_format_size((guint64)media_size);
                    }
                    close(fd);
                }

                NaqqallDevice *device = g_new0(NaqqallDevice, 1);
                device->path = g_strdup(path);
                device->device = g_strdup(path);
                device->model = g_strdup(dev_name); /* Or query DEV_MATCH_DEVICE for vendor/product */
                device->size = g_strdup(size);
                device->transport = g_strdup("USB");
                device->name = g_strdup_printf("%s (%s) - %s", device->model, device->size, device->path);
                device->is_usb = TRUE;
                device->removable = TRUE;

                devices = g_list_append(devices, device);

                g_free(dev_name);
                g_free(path);
                g_free(size);
            }
    } while (ccb.cdm.status == CAM_DEV_MATCH_MORE);

    g_free(matches);
    close(xpt_fd);
    return devices;
}

#endif



/* ============================================================
 * OpenBSD device discovery
 * ============================================================ */

GList *
naqall_detect_openbsd_devices(void){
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
naqall_detect_devices(void){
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
naqall_test_devices(void){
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


/* ============================================================
 * Image size
 * ============================================================ */

static gboolean
naqall_get_image_size(
    const gchar *path,
    guint64 *size,
    GError **error)
{
    GStatBuf st;

    if (g_stat(path, &st) != 0)
    {
        g_set_error(
            error,
            G_FILE_ERROR,
            g_file_error_from_errno(errno),
                    "Cannot access image: %s",
                    g_strerror(errno)
        );

        return FALSE;
    }

    if (!S_ISREG(st.st_mode) || st.st_size <= 0)
    {
        g_set_error_literal(
            error,
            G_FILE_ERROR,
            G_FILE_ERROR_INVAL,
            "Image must be a non-empty regular file."
        );

        return FALSE;
    }

    *size = (guint64)st.st_size;

    return TRUE;
}

/* ============================================================
 * Device capacity
 * ============================================================ */

static gboolean
naqall_get_device_size(
    const gchar *path,
    guint64 *size,
    GError **error)
{
    g_return_val_if_fail(path != NULL, FALSE);
    g_return_val_if_fail(size != NULL, FALSE);

    *size = 0;

    #ifdef __linux__

    /*
     * Linux exposes block-device capacity through sysfs.
     * The value is expressed in 512-byte sectors.
     */

    gchar *device = g_path_get_basename(path);

    gchar *sysfs_path = g_build_filename(
        "/sys/class/block",
        device,
        "size",
        NULL
    );

    gchar *contents = NULL;
    gboolean success = FALSE;

    if (g_file_get_contents(sysfs_path, &contents, NULL, error))
    {
        gchar *end = NULL;
        guint64 sectors = g_ascii_strtoull(contents, &end, 10);

        if (end != contents && sectors > 0 &&
            sectors <= G_MAXUINT64 / 512)
        {
            *size = sectors * 512;
            success = TRUE;
        }
        else
        {
            g_set_error_literal(
                error,
                G_FILE_ERROR,
                G_FILE_ERROR_INVAL,
                "Invalid device capacity reported by sysfs."
            );
        }
    }

    g_free(contents);
    g_free(sysfs_path);
    g_free(device);

    return success;

    #elif defined(__FreeBSD__)

    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0)
    {
        g_set_error(
            error,
            G_FILE_ERROR,
            g_file_error_from_errno(errno),
                    "Cannot open %s: %s",
                    path,
                    g_strerror(errno)
        );
        return FALSE;
    }

    off_t media_size = 0;
    if (ioctl(fd, DIOCGMEDIASIZE, &media_size) < 0 || media_size <= 0)
    {
        int err = errno;
        close(fd);
        g_set_error(
            error,
            G_FILE_ERROR,
            g_file_error_from_errno(err),
                    "Could not determine device capacity for %s: %s",
                    path,
                    g_strerror(err)
        );
        return FALSE;
    }

    close(fd);
    *size = (guint64)media_size;
    return TRUE;


    #else

    g_set_error_literal(
        error,
        G_FILE_ERROR,
        G_FILE_ERROR_NOSYS,
        "Device capacity detection is not supported on this platform."
    );

    return FALSE;

    #endif
}


/* Root Access*/
static gchar *
naqall_get_self_path(const char *argv0)
{
    #if defined(__linux__)
    gchar *exe = g_file_read_link("/proc/self/exe", NULL);
    if (exe)
        return exe;
    #elif defined(__FreeBSD__)
    /* Works even if procfs (/proc) is not mounted on FreeBSD */
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1 };
    char buf[PATH_MAX];
    size_t len = sizeof(buf);
    if (sysctl(mib, 4, buf, &len, NULL, 0) == 0 && len > 0)
        return g_strdup(buf);
    #endif
    return g_find_program_in_path(argv0) ? g_find_program_in_path(argv0) : g_strdup(argv0);
}

static void
naqall_ensure_root(int argc, char *argv[])
{
    if (geteuid() == 0)
        return;

    /* Avoid infinite re-exec loops if pkexec fails silently */
    if (g_getenv("NAQQALL_ELEVATED") != NULL)
        return;

    gchar *pkexec = g_find_program_in_path("pkexec");
    if (!pkexec) {
        g_warning("pkexec not found; running without root privileges.");
        return;
    }

    gchar *self = naqall_get_self_path(argv[0]);
    const char *display = g_getenv("DISPLAY");
    const char *xauth = g_getenv("XAUTHORITY");
    const char *wayland = g_getenv("WAYLAND_DISPLAY");
    const char *runtime_dir = g_getenv("XDG_RUNTIME_DIR");

    GPtrArray *args = g_ptr_array_new();
    g_ptr_array_add(args, pkexec);
    g_ptr_array_add(args, "env");
    g_ptr_array_add(args, "NAQQALL_ELEVATED=1");

    gchar *env_display = display ? g_strdup_printf("DISPLAY=%s", display) : NULL;
    gchar *env_xauth   = xauth   ? g_strdup_printf("XAUTHORITY=%s", xauth) : NULL;
    gchar *env_wayland = wayland ? g_strdup_printf("WAYLAND_DISPLAY=%s", wayland) : NULL;
    gchar *env_runtime = runtime_dir ? g_strdup_printf("XDG_RUNTIME_DIR=%s", runtime_dir) : NULL;

    if (env_display) g_ptr_array_add(args, env_display);
    if (env_xauth)   g_ptr_array_add(args, env_xauth);
    if (env_wayland) g_ptr_array_add(args, env_wayland);
    if (env_runtime) g_ptr_array_add(args, env_runtime);

    g_ptr_array_add(args, self);
    for (int i = 1; i < argc; i++)
        g_ptr_array_add(args, argv[i]);
    g_ptr_array_add(args, NULL);

    execv(pkexec, (char * const *)args->pdata);

    /* Only reached if execv fails */
    g_warning("Failed to re-exec via pkexec");
    g_free(env_display);
    g_free(env_xauth);
    g_free(env_wayland);
    g_free(env_runtime);
    g_free(self);
    g_free(pkexec);
    g_ptr_array_free(args, TRUE);
}
