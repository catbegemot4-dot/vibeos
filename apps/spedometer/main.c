/* VibeOS Pedometer samples the standard Linux IIO accelerometer channels. iio-sensor-proxy exposes orientation, not raw
 * acceleration, over D-Bus; reading its nonexistent "Accelerometer" property meant the old counter could never count. */
#include <vibeos.h>
#include <glib/gi18n.h>
#include <locale.h>
#include <math.h>
#include <errno.h>

#define APP_ID "vibeos.Pedometer"
#define DAILY_GOAL 10000u
#define SAMPLE_MS 50
#define MIN_STEP_US 300000

/* Raw IIO channel paths are standard across Linux devices; no phone model or sysfs device number is assumed. */
typedef struct {
  GtkWidget *window, *count, *progress, *goal_label, *distance_label, *status;
  GSettings *settings;
  char *x_path, *y_path, *z_path;
  guint sample_source;
  guint steps;
  gboolean active, armed, have_baseline;
  double bx, by, bz;
  gint64 last_step_us;
  gint64 last_sample_us;
} Pedometer;

static const char CSS[] =
  "window.pedometer { background-color: @vibeos_surface; color: @vibeos_on_surface; }"
  ".step-count { color: @vibeos_primary; }"
  ".step-card { background-color: @vibeos_surface_container; border-radius: 28dp; padding: 24dp; }"
  ".step-caption { color: @vibeos_on_surface_variant; font-size: 14sp; }"
  ".sensor-status { color: @vibeos_on_surface_variant; font-size: 14sp; }";

static const VibeosAboutInfo about_info = { .name = N_("Pedometer"), .icon_name = APP_ID };

static void
refresh_view (Pedometer *p)
{
  g_autofree char *count = g_strdup_printf (ngettext ("%u step", "%u steps", p->steps), p->steps);
  g_autofree char *goal = g_strdup_printf (_("%u steps daily goal"), DAILY_GOAL);
  g_autofree char *distance = g_strdup_printf (_("About %.2f km"), p->steps * 0.75 / 1000.0);
  if (p->count) gtk_label_set_text (GTK_LABEL (p->count), count);
  if (p->goal_label) gtk_label_set_text (GTK_LABEL (p->goal_label), goal);
  if (p->distance_label) gtk_label_set_text (GTK_LABEL (p->distance_label), distance);
  if (p->progress) gtk_progress_bar_set_fraction (GTK_PROGRESS_BAR (p->progress), MIN (1.0, (double) p->steps / DAILY_GOAL));
  g_settings_set_uint (p->settings, "steps", p->steps);
}

static void
set_status (Pedometer *p, const char *text)
{
  if (p->status) gtk_label_set_text (GTK_LABEL (p->status), text);
}

static gboolean
read_number (const char *path, double *value)
{
  g_autofree char *contents = NULL;
  char *end = NULL;
  if (!g_file_get_contents (path, &contents, NULL, NULL))
    return FALSE;
  errno = 0;
  double number = g_ascii_strtod (contents, &end);
  if (errno || end == contents || !isfinite (number))
    return FALSE;
  *value = number;
  return TRUE;
}

static void
clear_channels (Pedometer *p)
{
  g_clear_pointer (&p->x_path, g_free);
  g_clear_pointer (&p->y_path, g_free);
  g_clear_pointer (&p->z_path, g_free);
}

/* Find the first IIO device exposing the conventional raw X/Y/Z accelerometer channels. */
static gboolean
find_accelerometer (Pedometer *p)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GDir) devices = g_dir_open ("/sys/bus/iio/devices", 0, &error);
  const char *entry;
  clear_channels (p);
  if (!devices)
    return FALSE;

  while ((entry = g_dir_read_name (devices))) {
    if (!g_str_has_prefix (entry, "iio:device"))
      continue;
    g_autofree char *base = g_build_filename ("/sys/bus/iio/devices", entry, NULL);
    g_autofree char *x = g_build_filename (base, "in_accel_x_raw", NULL);
    g_autofree char *y = g_build_filename (base, "in_accel_y_raw", NULL);
    g_autofree char *z = g_build_filename (base, "in_accel_z_raw", NULL);
    double xv, yv, zv;
    if (read_number (x, &xv) && read_number (y, &yv) && read_number (z, &zv)) {
      p->x_path = g_steal_pointer (&x);
      p->y_path = g_steal_pointer (&y);
      p->z_path = g_steal_pointer (&z);
      return TRUE;
    }
  }
  return FALSE;
}

static gboolean
sample_accelerometer (gpointer data)
{
  Pedometer *p = data;
  double x, y, z;
  if (!p->active)
    return G_SOURCE_REMOVE;
  if (!read_number (p->x_path, &x) || !read_number (p->y_path, &y) || !read_number (p->z_path, &z)) {
    set_status (p, _("Accelerometer readings stopped. Check sensor access and try again."));
    p->sample_source = 0;
    return G_SOURCE_REMOVE;
  }

  gint64 now = g_get_monotonic_time ();
  if (!p->have_baseline) {
    p->bx = x; p->by = y; p->bz = z;
    p->have_baseline = TRUE;
    p->last_sample_us = now;
    return G_SOURCE_CONTINUE;
  }

  /* Compare the gravity-removed vector with gravity's raw magnitude, so the thresholds are scale-independent. */
  double gravity = MAX (1.0, sqrt (p->bx * p->bx + p->by * p->by + p->bz * p->bz));
  double dynamic = sqrt ((x - p->bx) * (x - p->bx) + (y - p->by) * (y - p->by) + (z - p->bz) * (z - p->bz));
  double movement = dynamic / gravity;
  double dt = CLAMP ((now - p->last_sample_us) / 1000000.0, 0.0, 0.25);
  p->last_sample_us = now;

  /* Follow posture changes only during quiet intervals; preserve footfall peaks for the detector. */
  if (movement < 0.12) {
    double blend = 1.0 - exp (-dt / 1.5);
    p->bx += (x - p->bx) * blend;
    p->by += (y - p->by) * blend;
    p->bz += (z - p->bz) * blend;
  }
  if (movement < 0.07)
    p->armed = TRUE;
  if (p->armed && movement > 0.16 && now - p->last_step_us >= MIN_STEP_US) {
    p->armed = FALSE;
    p->last_step_us = now;
    p->steps++;
    refresh_view (p);
  }
  return G_SOURCE_CONTINUE;
}

static void
start_sampling (Pedometer *p)
{
  if (p->sample_source || !p->active)
    return;
  if (!p->x_path && !find_accelerometer (p)) {
    set_status (p, _("No readable raw IIO accelerometer is available. iio-sensor-proxy reports screen orientation only."));
    return;
  }
  p->have_baseline = FALSE;
  p->armed = TRUE;
  p->last_step_us = g_get_monotonic_time ();
  set_status (p, _("Counting steps from the accelerometer"));
  p->sample_source = g_timeout_add (SAMPLE_MS, sample_accelerometer, p);
}

static void
set_active (Pedometer *p, gboolean active)
{
  p->active = active;
  if (active)
    start_sampling (p);
  else {
    g_clear_handle_id (&p->sample_source, g_source_remove);
    p->have_baseline = FALSE;
  }
}

static void
on_window_state (GObject *object, GParamSpec *pspec, gpointer data)
{
  Pedometer *p = data;
  set_active (p, gtk_window_is_active (GTK_WINDOW (p->window))
                 && !gtk_window_is_suspended (GTK_WINDOW (p->window)));
}

static gboolean
on_close (GtkWindow *window, gpointer data)
{
  set_active (data, FALSE);
  return FALSE;
}

static void
on_reset (GtkButton *button, gpointer data)
{
  Pedometer *p = data;
  p->steps = 0;
  refresh_view (p);
}

static void
on_more (GtkWidget *button, gpointer data)
{
  VibeosMenu *menu = vibeos_menu_new ();
  vibeos_menu_append_about (menu, &about_info);
  vibeos_menu_present (menu, button);
}

static GtkWidget *
make_label (const char *text, const char *style)
{
  GtkWidget *label = gtk_label_new (text);
  gtk_widget_add_css_class (label, style);
  return label;
}

static void
on_activate (GtkApplication *app, gpointer data)
{
  Pedometer *p = data;
  if (p->window) {
    gtk_window_present (GTK_WINDOW (p->window));
    return;
  }
  p->window = vibeos_window_new (app);
  gtk_widget_add_css_class (p->window, "pedometer");
  gtk_window_set_title (GTK_WINDOW (p->window), _("Steps"));
  vibeos_layout_get_for_window (GTK_WINDOW (p->window));

  GtkWidget *root = gtk_box_new (GTK_ORIENTATION_VERTICAL, 20);
  gtk_widget_set_margin_top (root, 24);
  gtk_widget_set_margin_bottom (root, 24);
  gtk_widget_set_margin_start (root, 24);
  gtk_widget_set_margin_end (root, 24);
  gtk_box_append (GTK_BOX (root), make_label (_("Today"), "vibeos-title-large"));
  GtkWidget *card = gtk_box_new (GTK_ORIENTATION_VERTICAL, 16);
  gtk_widget_add_css_class (card, "step-card");
  gtk_widget_set_valign (card, GTK_ALIGN_CENTER);
  gtk_widget_set_vexpand (card, TRUE);
  p->count = make_label ("0", "vibeos-display-large");
  gtk_widget_add_css_class (p->count, "step-count");
  gtk_box_append (GTK_BOX (card), p->count);
  gtk_box_append (GTK_BOX (card), make_label (_("Steps"), "vibeos-title-medium"));
  p->progress = gtk_progress_bar_new ();
  gtk_widget_set_size_request (p->progress, -1, 8);
  gtk_box_append (GTK_BOX (card), p->progress);
  p->goal_label = make_label ("", "step-caption");
  gtk_box_append (GTK_BOX (card), p->goal_label);
  p->distance_label = make_label ("", "step-caption");
  gtk_box_append (GTK_BOX (card), p->distance_label);
  gtk_box_append (GTK_BOX (root), card);
  p->status = make_label (_("Starting accelerometer…"), "sensor-status");
  gtk_label_set_wrap (GTK_LABEL (p->status), TRUE);
  gtk_label_set_justify (GTK_LABEL (p->status), GTK_JUSTIFY_CENTER);
  gtk_box_append (GTK_BOX (root), p->status);
  GtkWidget *reset = vibeos_text_button_new (_("Reset today"));
  g_signal_connect (reset, "clicked", G_CALLBACK (on_reset), p);
  gtk_box_append (GTK_BOX (root), reset);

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
  vibeos_window_set_content (GTK_WINDOW (p->window), overlay);
  g_signal_connect (p->window, "notify::is-active", G_CALLBACK (on_window_state), p);
  g_signal_connect (p->window, "notify::suspended", G_CALLBACK (on_window_state), p);
  g_signal_connect (p->window, "close-request", G_CALLBACK (on_close), p);
  gtk_window_present (GTK_WINDOW (p->window));
  refresh_view (p);
  on_window_state (G_OBJECT (p->window), NULL, p);
}

static void
on_startup (GApplication *app, gpointer data)
{
  Pedometer *p = data;
  vibeos_init_full (VIBEOS_INIT_SCALED_TEXT);
  vibeos_css_load_string (CSS, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
  p->settings = g_settings_new ("vibeos.Pedometer");
  g_autoptr (GDateTime) now = g_date_time_new_now_local ();
  g_autofree char *today = g_date_time_format (now, "%F");
  g_autofree char *saved_day = g_settings_get_string (p->settings, "day");
  if (g_strcmp0 (today, saved_day) != 0) {
    g_settings_set_string (p->settings, "day", today);
    g_settings_set_uint (p->settings, "steps", 0);
  }
  p->steps = g_settings_get_uint (p->settings);
}

int
main (int argc, char **argv)
{
  Pedometer p = {0};
  setlocale (LC_ALL, "");
  bindtextdomain (GETTEXT_PACKAGE, LOCALEDIR);
  bind_textdomain_codeset (GETTEXT_PACKAGE, "UTF-8");
  textdomain (GETTEXT_PACKAGE);
  g_autoptr (GtkApplication) app = gtk_application_new (APP_ID, G_APPLICATION_DEFAULT_FLAGS);
  g_signal_connect (app, "startup", G_CALLBACK (on_startup), &p);
  g_signal_connect (app, "activate", G_CALLBACK (on_activate), &p);
  int status = g_application_run (G_APPLICATION (app), argc, argv);
  g_clear_handle_id (&p.sample_source, g_source_remove);
  clear_channels (&p);
  g_clear_object (&p.settings);
  return status;
}
