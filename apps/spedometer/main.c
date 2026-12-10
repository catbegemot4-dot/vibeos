/* VibeOS Pedometer is a touch-first daily step counter. It reads iio-sensor-proxy's accelerometer on the system bus,
 * detects vertical acceleration peaks locally, and persists the daily total in GSettings; it never uses the network. */
#include <vibeos.h>
#include <glib/gi18n.h>
#include <locale.h>
#include <math.h>

#define APP_ID       "vibeos.Pedometer"
#define SENSOR_BUS   "net.hadess.SensorProxy"
#define SENSOR_PATH  "/net/hadess/SensorProxy"
#define SENSOR_IF    "net.hadess.SensorProxy"
#define DAILY_GOAL   10000u
#define MIN_STEP_US  300000

typedef struct {
  GtkWidget *window, *count, *progress, *goal_label, *distance_label, *status;
  GDBusProxy *sensor;
  GSettings *settings;
  guint steps;
  gboolean armed, active, claimed, proxy_requested;
  double baseline;
  gint64 last_step_us;
} Pedometer;

static const char CSS[] =
  "window.pedometer { background-color: @vibeos_surface; color: @vibeos_on_surface; }"
  ".step-count { color: @vibeos_primary; }"
  ".step-card { background-color: @vibeos_surface_container; border-radius: 28dp; padding: 24dp; }"
  ".step-caption { color: @vibeos_on_surface_variant; font-size: 14sp; }"
  ".sensor-status { color: @vibeos_on_surface_variant; font-size: 14sp; }";

static const VibeosAboutInfo about_info = {
  .name = N_("Pedometer"),
  .icon_name = APP_ID,
};

static void
refresh_view (Pedometer *p)
{
  g_autofree char *count = g_strdup_printf (ngettext ("%u step", "%u steps", p->steps), p->steps);
  g_autofree char *goal = g_strdup_printf (_("%u steps daily goal"), DAILY_GOAL);
  g_autofree char *distance = g_strdup_printf (_("About %.2f km"), p->steps * 0.75 / 1000.0);
  if (p->count)
    gtk_label_set_text (GTK_LABEL (p->count), count);
  if (p->goal_label)
    gtk_label_set_text (GTK_LABEL (p->goal_label), goal);
  if (p->distance_label)
    gtk_label_set_text (GTK_LABEL (p->distance_label), distance);
  if (p->progress)
    gtk_progress_bar_set_fraction (GTK_PROGRESS_BAR (p->progress), MIN (1.0, (double) p->steps / DAILY_GOAL));
  g_settings_set_uint (p->settings, "steps", p->steps);
}

static void
set_sensor_status (Pedometer *p, const char *text)
{
  if (p->status)
    gtk_label_set_text (GTK_LABEL (p->status), text);
}

/* A slowly adapting gravity baseline plus hysteresis and a refractory interval filters sensor noise. */
static void
on_sensor_properties (GDBusProxy *proxy, GVariant *changed, GStrv invalidated, gpointer data)
{
  Pedometer *p = data;
  GVariant *reading = g_variant_lookup_value (changed, "Accelerometer", G_VARIANT_TYPE ("(ddd)"));
  if (!reading)
    return;

  double x, y, z;
  g_variant_get (reading, "(ddd)", &x, &y, &z);
  g_variant_unref (reading);
  double magnitude = sqrt (x * x + y * y + z * z);
  if (p->baseline <= 0.0 || fabs (magnitude - p->baseline) < 0.8)
    p->baseline = p->baseline <= 0.0 ? magnitude : p->baseline * 0.96 + magnitude * 0.04;
  double movement = fabs (magnitude - p->baseline);
  gint64 now = g_get_monotonic_time ();

  if (movement < 0.75)
    p->armed = TRUE;
  if (p->active && p->armed && movement > 1.35 && now - p->last_step_us >= MIN_STEP_US) {
    p->armed = FALSE;
    p->last_step_us = now;
    p->steps++;
    refresh_view (p);
  }
}

static void
on_claimed (GObject *object, GAsyncResult *result, gpointer data)
{
  Pedometer *p = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = g_dbus_proxy_call_finish (G_DBUS_PROXY (object), result, &error);
  if (!reply) {
    p->claimed = FALSE;
    g_message ("pedometer: cannot claim accelerometer: %s", error->message);
    set_sensor_status (p, _("Motion sensor could not be started. Check sensor service and try again."));
    return;
  }
  p->claimed = TRUE;
  set_sensor_status (p, _("Counting steps from the accelerometer"));
  if (!p->active && p->sensor) {
    g_dbus_proxy_call (p->sensor, "ReleaseAccelerometer", NULL, G_DBUS_CALL_FLAGS_NONE, 1000, NULL, NULL, NULL);
    p->claimed = FALSE;
  }
}

static void
claim_sensor (Pedometer *p)
{
  if (p->active && p->sensor && !p->claimed)
    g_dbus_proxy_call (p->sensor, "ClaimAccelerometer", NULL, G_DBUS_CALL_FLAGS_NONE, 3000, NULL, on_claimed, p);
}

static void
on_proxy_ready (GObject *object, GAsyncResult *result, gpointer data)
{
  Pedometer *p = data;
  g_autoptr (GError) error = NULL;
  p->sensor = g_dbus_proxy_new_for_bus_finish (result, &error);
  p->proxy_requested = FALSE;
  if (!p->sensor) {
    g_message ("pedometer: sensor service unavailable: %s", error->message);
    set_sensor_status (p, _("No accelerometer service is available. Steps cannot be counted."));
    return;
  }

  g_autoptr (GVariant) has = g_dbus_proxy_get_cached_property (p->sensor, "HasAccelerometer");
  if (has && !g_variant_get_boolean (has)) {
    set_sensor_status (p, _("This device does not report an accelerometer."));
    g_clear_object (&p->sensor);
    return;
  }
  g_signal_connect (p->sensor, "g-properties-changed", G_CALLBACK (on_sensor_properties), p);
  claim_sensor (p);
}

static void
set_active (Pedometer *p, gboolean active)
{
  if (p->active == active)
    return;
  p->active = active;
  if (active) {
    if (!p->sensor && !p->proxy_requested) {
      p->proxy_requested = TRUE;
      set_sensor_status (p, _("Connecting to accelerometer…"));
      g_dbus_proxy_new_for_bus (G_BUS_TYPE_SYSTEM, G_DBUS_PROXY_FLAGS_NONE, NULL, SENSOR_BUS, SENSOR_PATH, SENSOR_IF,
                                NULL, on_proxy_ready, p);
    } else {
      claim_sensor (p);
    }
  } else if (p->claimed && p->sensor) {
    g_dbus_proxy_call (p->sensor, "ReleaseAccelerometer", NULL, G_DBUS_CALL_FLAGS_NONE, 1000, NULL, NULL, NULL);
    p->claimed = FALSE;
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

  p->status = make_label (_("Connecting to accelerometer…"), "sensor-status");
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
  p->armed = TRUE;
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
  if (p.claimed && p.sensor)
    g_dbus_proxy_call (p.sensor, "ReleaseAccelerometer", NULL, G_DBUS_CALL_FLAGS_NONE, 1000, NULL, NULL, NULL);
  g_clear_object (&p.sensor);
  g_clear_object (&p.settings);
  return status;
}
