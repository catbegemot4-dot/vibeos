/* VibeOS Photo Editor keeps a small set of non-destructive edits in memory and saves a copy locally with GdkPixbuf. */
#include <vibeos.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib/gi18n.h>
#include <locale.h>

#define APP_ID "vibeos.PhotoEditor"
static GtkWidget *window, *picture, *hint;
static GdkPixbuf *original, *edited;

static const VibeosAboutInfo about_info = {
  .name = N_("Photo Editor"),
  .icon_name = APP_ID,
};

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
    g_autofree char *path = g_file_get_path (file);
    GdkPixbuf *pixbuf = path ? gdk_pixbuf_new_from_file (path, &error) : NULL;
    if (!pixbuf) {
      g_warning ("photo editor: cannot open image: %s", error ? error->message : "non-local file is unsupported");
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
    g_autofree char *lower = path ? g_ascii_strdown (path, -1) : NULL;
    const char *format = lower && g_str_has_suffix (lower, ".png") ? "png" :
                         lower && g_str_has_suffix (lower, ".webp") ? "webp" : "jpeg";
    g_autoptr (GError) error = NULL;
    if (!path || !gdk_pixbuf_save (edited, path, format, &error, NULL))
      g_warning ("photo editor: cannot save image: %s", error ? error->message : "non-local file is unsupported");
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
replace_image (GdkPixbuf *next)
{
  if (!next)
    return;
  g_clear_object (&edited);
  edited = next;
  show_image ();
}

static void
rotate (GtkButton *button, gpointer data)
{
  if (!edited)
    return;
  GdkPixbufRotation direction = GPOINTER_TO_INT (data) ? GDK_PIXBUF_ROTATE_CLOCKWISE : GDK_PIXBUF_ROTATE_COUNTERCLOCKWISE;
  replace_image (gdk_pixbuf_rotate_simple (edited, direction));
}

static void
on_mirror (GtkButton *button, gpointer data)
{
  if (edited)
    replace_image (gdk_pixbuf_flip (edited, TRUE));
}

static void
on_grayscale (GtkButton *button, gpointer data)
{
  if (!edited)
    return;
  GdkPixbuf *next = gdk_pixbuf_copy (edited);
  gdk_pixbuf_saturate_and_pixelate (edited, next, 0.0, FALSE);
  replace_image (next);
}

static void
on_reset (GtkButton *button, gpointer data)
{
  if (original)
    replace_image (gdk_pixbuf_copy (original));
}

static GtkWidget *
make_button (const char *icon, const char *label, GCallback callback, gpointer data)
{
  GtkWidget *button = vibeos_icon_button_new (icon);
  gtk_widget_set_tooltip_text (button, label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (button), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
  g_signal_connect (button, "clicked", callback, data);
  return button;
}

static void
on_more (GtkWidget *button, gpointer data)
{
  VibeosMenu *menu = vibeos_menu_new ();
  vibeos_menu_append_about (menu, &about_info);
  vibeos_menu_present (menu, button);
}

static void
on_activate (GtkApplication *app, gpointer data)
{
  if (window) {
    gtk_window_present (GTK_WINDOW (window));
    return;
  }
  window = vibeos_window_new (app);
  gtk_widget_add_css_class (window, "photo-editor");
  gtk_window_set_title (GTK_WINDOW (window), _("Photo Editor"));
  vibeos_layout_get_for_window (GTK_WINDOW (window));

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

  GtkWidget *overlay = gtk_overlay_new ();
  gtk_overlay_set_child (GTK_OVERLAY (overlay), root);
  GtkWidget *more = vibeos_icon_button_new ("vibeos-more-symbolic");
  gtk_accessible_update_property (GTK_ACCESSIBLE (more), GTK_ACCESSIBLE_PROPERTY_LABEL, _("More options"), -1);
  gtk_widget_add_css_class (more, "vibeos-top-bar-end");
  gtk_widget_set_halign (more, GTK_ALIGN_END);
  gtk_widget_set_valign (more, GTK_ALIGN_START);
  gtk_widget_set_margin_top (more, (VIBEOS_TOP_BAR_HEIGHT - 48) / 2);
  g_signal_connect (more, "clicked", G_CALLBACK (on_more), NULL);
  gtk_overlay_add_overlay (GTK_OVERLAY (overlay), more);
  vibeos_window_set_content (GTK_WINDOW (window), overlay);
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
