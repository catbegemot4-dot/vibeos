/* VibeOS Photo Editor is a touch-first local image editor: open, rotate, mirror, desaturate, reset and save with
 * GdkPixbuf. It does not upload photos or require network access. */
#include <vibeos.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib/gi18n.h>
#include <locale.h>

#define APP_ID "vibeos.PhotoEditor"
static GtkWidget *window, *picture, *hint;
static GdkPixbuf *original, *edited;

static void
show_image (void)
{
  gtk_picture_set_pixbuf (GTK_PICTURE (picture), edited);
  gtk_widget_set_visible (hint, edited == NULL);
}

static void
on_open_done (GtkNativeDialog *dialog, int response, gpointer data)
{
  if (response == GTK_RESPONSE_ACCEPT) {
    g_autoptr (GFile) file = gtk_file_chooser_get_file (GTK_FILE_CHOOSER (dialog));
    g_autoptr (GError) error = NULL;
    GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file (g_file_get_path (file), &error);
    if (!pixbuf) {
      g_warning ("photo editor: cannot open image: %s", error->message);
    } else {
      g_clear_object (&original);
      g_clear_object (&edited);
      original = pixbuf;
      edited = gdk_pixbuf_copy (original);
      show_image ();
    }
  }
  g_object_unref (dialog);
}

static void
on_save_done (GtkNativeDialog *dialog, int response, gpointer data)
{
  if (response == GTK_RESPONSE_ACCEPT && edited) {
    g_autoptr (GFile) file = gtk_file_chooser_get_file (GTK_FILE_CHOOSER (dialog));
    g_autofree char *path = g_file_get_path (file);
    g_autofree char *lower = g_ascii_strdown (path, -1);
    const char *format = g_str_has_suffix (lower, ".png") ? "png" :
                         g_str_has_suffix (lower, ".webp") ? "webp" : "jpeg";
    g_autoptr (GError) error = NULL;
    if (!gdk_pixbuf_save (edited, path, format, &error, NULL))
      g_warning ("photo editor: cannot save image: %s", error->message);
  }
  g_object_unref (dialog);
}

static void
on_open (GtkButton *button, gpointer data)
{
  GtkFileChooserNative *chooser = gtk_file_chooser_native_new (_("Open photo"), GTK_WINDOW (window),
                                                                GTK_FILE_CHOOSER_ACTION_OPEN, _("Open"), _("Cancel"));
  GtkFileFilter *filter = gtk_file_filter_new ();
  gtk_file_filter_set_name (filter, _("Images"));
  gtk_file_filter_add_pixbuf_formats (filter);
  gtk_file_chooser_add_filter (GTK_FILE_CHOOSER (chooser), filter);
  g_signal_connect (chooser, "response", G_CALLBACK (on_open_done), NULL);
  gtk_native_dialog_show (GTK_NATIVE_DIALOG (chooser));
}

static void
on_save (GtkButton *button, gpointer data)
{
  if (!edited)
    return;
  GtkFileChooserNative *chooser = gtk_file_chooser_native_new (_("Save photo"), GTK_WINDOW (window),
                                                                GTK_FILE_CHOOSER_ACTION_SAVE, _("Save"), _("Cancel"));
  gtk_file_chooser_set_current_name (GTK_FILE_CHOOSER (chooser), "edited-photo.jpg");
  g_signal_connect (chooser, "response", G_CALLBACK (on_save_done), NULL);
  gtk_native_dialog_show (GTK_NATIVE_DIALOG (chooser));
}

static void
rotate (GtkButton *button, gpointer data)
{
  if (!edited)
    return;
  GdkPixbufRotation direction = GPOINTER_TO_INT (data) ? GDK_PIXBUF_ROTATE_CLOCKWISE : GDK_PIXBUF_ROTATE_COUNTERCLOCKWISE;
  GdkPixbuf *next = gdk_pixbuf_rotate_simple (edited, direction);
  g_set_object (&edited, next);
  g_object_unref (next);
  show_image ();
}

static void
on_mirror (GtkButton *button, gpointer data)
{
  if (!edited)
    return;
  GdkPixbuf *next = gdk_pixbuf_flip (edited, TRUE);
  g_set_object (&edited, next);
  g_object_unref (next);
  show_image ();
}

static void
on_grayscale (GtkButton *button, gpointer data)
{
  if (!edited)
    return;
  GdkPixbuf *next = gdk_pixbuf_copy (edited);
  gdk_pixbuf_saturate_and_pixelate (edited, next, 0.0, FALSE);
  g_set_object (&edited, next);
  g_object_unref (next);
  show_image ();
}

static void
on_reset (GtkButton *button, gpointer data)
{
  if (!original)
    return;
  g_set_object (&edited, original);
  g_object_unref (edited);
  edited = gdk_pixbuf_copy (original);
  show_image ();
}

static GtkWidget *
make_button (const char *icon, const char *label, GCallback callback, gpointer data)
{
  GtkWidget *button = gtk_button_new_from_icon_name (icon);
  gtk_widget_set_tooltip_text (button, label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (button), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
  gtk_widget_set_size_request (button, 48, 48);
  g_signal_connect (button, "clicked", callback, data);
  return button;
}

static void
on_activate (GtkApplication *app, gpointer data)
{
  if (window) {
    gtk_window_present (GTK_WINDOW (window));
    return;
  }
  window = vibeos_window_new (app);
  gtk_window_set_title (GTK_WINDOW (window), _("Photo Editor"));
  gtk_window_set_default_size (GTK_WINDOW (window), 400, 720);
  GtkWidget *root = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  GtkWidget *actions = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 4);
  gtk_widget_set_halign (actions, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (actions), make_button ("document-open-symbolic", _("Open photo"), G_CALLBACK (on_open), NULL));
  gtk_box_append (GTK_BOX (actions), make_button ("object-rotate-right-symbolic", _("Rotate right"), G_CALLBACK (rotate), GINT_TO_POINTER (1)));
  gtk_box_append (GTK_BOX (actions), make_button ("object-rotate-left-symbolic", _("Rotate left"), G_CALLBACK (rotate), GINT_TO_POINTER (0)));
  gtk_box_append (GTK_BOX (actions), make_button ("object-flip-horizontal-symbolic", _("Mirror"), G_CALLBACK (on_mirror), NULL));
  gtk_box_append (GTK_BOX (actions), make_button ("color-select-symbolic", _("Black and white"), G_CALLBACK (on_grayscale), NULL));
  gtk_box_append (GTK_BOX (actions), make_button ("edit-undo-symbolic", _("Reset edits"), G_CALLBACK (on_reset), NULL));
  gtk_box_append (GTK_BOX (actions), make_button ("document-save-symbolic", _("Save photo"), G_CALLBACK (on_save), NULL));
  gtk_box_append (GTK_BOX (root), actions);

  GtkWidget *frame = gtk_frame_new (NULL);
  gtk_widget_set_hexpand (frame, TRUE);
  gtk_widget_set_vexpand (frame, TRUE);
  picture = gtk_picture_new ();
  gtk_picture_set_can_shrink (GTK_PICTURE (picture), TRUE);
  gtk_picture_set_content_fit (GTK_PICTURE (picture), GTK_CONTENT_FIT_CONTAIN);
  gtk_frame_set_child (GTK_FRAME (frame), picture);
  gtk_box_append (GTK_BOX (root), frame);
  hint = gtk_label_new (_("Open a photo to start editing."));
  gtk_widget_add_css_class (hint, "vibeos-body-large");
  gtk_box_append (GTK_BOX (root), hint);
  vibeos_window_set_content (GTK_WINDOW (window), root);
  gtk_window_present (GTK_WINDOW (window));
}

static void
on_startup (GApplication *app, gpointer data)
{
  vibeos_init_full (VIBEOS_INIT_SCALED_TEXT);
}

int
main (int argc, char **argv)
{
  setlocale (LC_ALL, "");
  bindtextdomain (GETTEXT_PACKAGE, LOCALEDIR);
  bind_textdomain_codeset (GETTEXT_PACKAGE, "UTF-8");
  textdomain (GETTEXT_PACKAGE);
  g_autoptr (GtkApplication) app = gtk_application_new (APP_ID, G_APPLICATION_DEFAULT_FLAGS);
  g_signal_connect (app, "startup", G_CALLBACK (on_startup), NULL);
  g_signal_connect (app, "activate", G_CALLBACK (on_activate), NULL);
  int status = g_application_run (G_APPLICATION (app), argc, argv);
  g_clear_object (&original);
  g_clear_object (&edited);
  return status;
}
