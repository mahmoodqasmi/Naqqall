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
#include <sys/wait.h>
#include <sys/disk.h>
#include <devinfo.h>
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
             * Simulation mode
             * ================================================ */

            g_print("[DEBUG] Simulation mode enabled.\n");

            set_status(app, "Simulating image writing...");

            GtkWidget *info = gtk_message_dialog_new(
                GTK_WINDOW(app->window),
                                                     GTK_DIALOG_MODAL,
                                                     GTK_MESSAGE_INFO,
                                                     GTK_BUTTONS_OK,
                                                     "Simulation completed successfully!\n\n"
                                                     "No data was written to the USB device."
            );

            gtk_dialog_run(GTK_DIALOG(info));
            gtk_widget_destroy(info);

        }
        else{

            /* ================================================
             * Actual image writing
             * ================================================ */

            g_print("[DEBUG] Starting image writing...\n");

            set_status(app, "Writing image to USB device...");

            gtk_widget_set_sensitive(app->burn_button, FALSE);

            gchar *argv[] =
            {
                "pkexec",
                "dd",
                g_strdup_printf("if=%s", image),
                g_strdup_printf("of=%s", device),
                "bs=4M",
                "status=progress",
                "conv=fsync",
                NULL
            };

            GError *error = NULL;
            gint exit_status = 0;

            gboolean success = g_spawn_sync(
                NULL,
                argv,
                NULL,
                G_SPAWN_SEARCH_PATH,
                NULL,
                NULL,
                NULL,
                NULL,
                &exit_status,
                &error
            );

            g_free(argv[2]);
            g_free(argv[3]);

            gtk_widget_set_sensitive(app->burn_button, TRUE);

            if (!success){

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
            else if (WIFEXITED(exit_status) &&
                WEXITSTATUS(exit_status) == 0){

                g_print("[DEBUG] Image writing completed successfully.\n");

            set_status(app, "Image writing completed successfully.");

            GtkWidget *info = gtk_message_dialog_new(
                GTK_WINDOW(app->window),
                                                     GTK_DIALOG_MODAL,
                                                     GTK_MESSAGE_INFO,
                                                     GTK_BUTTONS_OK,
                                                     "Image successfully written to:\n%s",
                                                     device
            );

            gtk_dialog_run(GTK_DIALOG(info));
            gtk_widget_destroy(info);

                }
                else{

                    g_print("[ERROR] dd failed. Exit status: %d\n",
                            exit_status);

                    set_status(app, "Image writing failed.");

                    GtkWidget *info = gtk_message_dialog_new(
                        GTK_WINDOW(app->window),
                                                             GTK_DIALOG_MODAL,
                                                             GTK_MESSAGE_ERROR,
                                                             GTK_BUTTONS_OK,
                                                             "Image writing failed!\n\n"
                                                             "Please check the image and destination device."
                    );

                    gtk_dialog_run(GTK_DIALOG(info));
                    gtk_widget_destroy(info);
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

    GdkPixbuf *original_logo = gdk_pixbuf_new_from_file(
        "images/icon.png",
        NULL
    );

    GdkPixbuf *about_logo = NULL;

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

    GdkPixbuf *app_icon = gdk_pixbuf_new_from_file(
        "images/icon.png",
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

    /* Enabled by default for safety. */
    gtk_toggle_button_set_active(
        GTK_TOGGLE_BUTTON(app.simulate_check),
                                 TRUE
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

typedef struct{
    GList *devices;

} FreeBSDDeviceList;


/*
 * Check whether a disk belongs to a USB mass-storage device.
 */

static gboolean
naqall_freebsd_is_usb(struct devinfo_dev *dev){
    devinfo_handle_t parent_handle = dev->dd_parent;

    while (parent_handle != 0)
    {
        struct devinfo_dev *parent =
        devinfo_handle_to_device(parent_handle);

        if (!parent)
            break;

        if ((parent->dd_drivername &&
            g_str_equal(parent->dd_drivername, "umass")) ||
            (parent->dd_name &&
            g_str_has_prefix(parent->dd_name, "umass")))
        {
            return TRUE;
        }

        parent_handle = parent->dd_parent;
    }

    return FALSE;
}


/*
 * Add a USB disk to the device list.
 */

static void
naqall_freebsd_add_disk(
    struct devinfo_dev *dev,
    FreeBSDDeviceList *list){
    if (!dev->dd_name || !dev->dd_drivername)
        return;

    if (!g_str_equal(dev->dd_drivername, "da"))
        return;

    if (!naqall_freebsd_is_usb(dev))
        return;

    gchar *path = g_strdup_printf(
        "/dev/%s",
        dev->dd_name
    );

    gchar *size = g_strdup("Unknown");

    gint fd = open(path, O_RDONLY | O_NONBLOCK);

    if (fd >= 0){
        off_t media_size = 0;

        if (ioctl(fd, DIOCGMEDIASIZE, &media_size) == 0 &&
            media_size > 0)
        {
            g_free(size);

            size = g_format_size(
                (guint64)media_size
            );
        }

        close(fd);
    }

    const gchar *model =
    dev->dd_desc && dev->dd_desc[0]
    ? dev->dd_desc
    : dev->dd_name;

    NaqqallDevice *device = g_new0(
        NaqqallDevice,
        1
    );

    device->path = g_strdup(path);
    device->device = g_strdup(path);

    device->model = g_strdup(model);
    device->size = g_strdup(size);
    device->transport = g_strdup("USB");

    device->name = g_strdup_printf(
        "%s (%s) - %s",
                                   device->model,
                                   device->size,
                                   device->path
    );

    device->is_usb = TRUE;
    device->removable = TRUE;

    list->devices = g_list_append(
        list->devices,
        device
    );

    g_free(path);
    g_free(size);
}


/*
 * Recursively traverse the FreeBSD device tree.
 */

static int
naqall_freebsd_visit_device(
    struct devinfo_dev *dev,
    void *data){
    FreeBSDDeviceList *list = data;

    naqall_freebsd_add_disk(dev, list);

    devinfo_foreach_device_child(
        dev,
        naqall_freebsd_visit_device,
        data
    );

    return 0;
}


/*
 * Main FreeBSD device discovery function.
 */

GList *
naqall_detect_freebsd_devices(void){
    FreeBSDDeviceList list = { NULL };

    if (devinfo_init() != 0){
        g_warning(
            "Could not initialize FreeBSD device information."
        );

        return NULL;
    }

    struct devinfo_dev *root =
    devinfo_handle_to_device(DEVINFO_ROOT_DEVICE);

    if (!root){
        g_warning(
            "Could not retrieve FreeBSD device tree."
        );

        devinfo_free();

        return NULL;
    }

    naqall_freebsd_visit_device(
        root,
        &list
    );

    devinfo_free();

    return list.devices;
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

    /*
     * FreeBSD diskinfo reports device capacity.
     */

    gchar *argv[] = {
        "diskinfo",
        (gchar *)path,
        NULL
    };

    gchar *stdout_data = NULL;
    GError *spawn_error = NULL;
    gint exit_status = 0;

    gboolean success = g_spawn_sync(
        NULL,
        argv,
        NULL,
        G_SPAWN_SEARCH_PATH,
        NULL,
        NULL,
        &stdout_data,
        NULL,
        &exit_status,
        &spawn_error
    );

    if (!success)
    {
        g_propagate_prefixed_error(
            error,
            spawn_error,
            "Cannot execute diskinfo: "
        );

        g_free(stdout_data);
        return FALSE;
    }

    if (!WIFEXITED(exit_status) || WEXITSTATUS(exit_status) != 0)
    {
        g_set_error_literal(
            error,
            G_FILE_ERROR,
            G_FILE_ERROR_FAILED,
            "diskinfo could not determine device capacity."
        );

        g_free(stdout_data);
        return FALSE;
    }

    gchar **fields = g_strsplit_set(stdout_data, " \t\n", -1);

    for (gint i = 0; fields[i] != NULL; i++)
    {
        if (fields[i][0] == '\0')
            continue;

        gchar *end = NULL;
        guint64 capacity = g_ascii_strtoull(fields[i], &end, 10);

        if (end != fields[i] && *end == '\0' && capacity > 0)
        {
            *size = capacity;
            break;
        }
    }

    g_strfreev(fields);
    g_free(stdout_data);

    if (*size == 0)
    {
        g_set_error_literal(
            error,
            G_FILE_ERROR,
            G_FILE_ERROR_FAILED,
            "Could not parse device capacity from diskinfo."
        );

        return FALSE;
    }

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
