/* VibeOS Pedometer counts walking steps from the stock iio-sensor-proxy accelerometer. It claims the sensor only while
 * the app is visible, persists today's total in GSettings, and remains useful with a clear message when no sensor exists. */
#include <vibeos.h>
#include <glib/gi18n.h>
#include <locale.h>
#include <math.h>

#define APP_ID "vibeos.Pedometer"
#define SENSOR_BUS "net.hadess.SensorProxy"
#define SENSOR_PATH "/net/hadess/SensorProxy/Accelerometer"
#define SENSOR_IF "net.hadess.SensorProxy"

static GtkWidget *window, *count_label, *status_label;
static GDBusProxy *sensor;
static GSettings *settings;
static guint steps;
static gboolean armed = TRUE;
static gint64 last_step_us;

static void
refresh_count (void)
{
  g_autofree char *text = g_strdup_printf (ngettext ("%u step", "%u steps", steps), steps);
  gtk_label_set_text (GTK_LABEL (count_label), text);
  g_settings_set_uint (settings, "steps", steps);
}

static void
on_sensor_properties (GDBusProxy *proxy, GVariant *changed, GStrv invalidated, gpointer data)
{
  GVariant *reading = g_variant_lookup_value (changed, "Accelerometer", G_VARIANT_TYPE ("(ddd)"));
  if (!reading)
    return;

  double x, y, z;
  g_variant_get (reading, "(ddd)", &x, &y, &z);
  g_variant_unref (reading);
  double magnitude = sqrt (x * x + y * y + z * z);
  double movement = fabs (magnitude - 9.80665);
  gint64 now = g_get_monotonic_time ();

  /* A step arms again below the low threshold; the cooldown rejects repeated peaks from one footfall. */
  if (movement < 1.0)
    armed = TRUE;
  if (armed && movement > 1.65 && now - last_step_us > 300000) {
    armed = FALSE;
    last_step_us = now;
    steps++;
    refresh_count ();
  }
}

static void
on_claimed (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = g_dbus_proxy_call_finish (G_DBUS_PROXY (object), result, &error);
  if (!reply) {
    g_message ("pedometer: cannot claim accelerometer: %s", error->message);
    gtk_label_set_text (GTK_LABEL (status_label), _("The motion sensor could not be started."));
    return;
  }
  gtk_label_set_text (GTK_LABEL (status_label), _("Keep your phone with you while you walk."));
}

static void
on_proxy_ready (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autoptr (GError) error = NULL;
  sensor = g_dbus_proxy_new_for_bus_finish (result, &error);
  if (!sensor) {
    g_message ("pedometer: sensor service unavailable: %s", error->message);
    gtk_label_set_text (GTK_LABEL (status_label), _("No motion sensor service is available."));
    return;
  }
  g_signal_connect (sensor, "g-properties-changed", G_CALLBACK (on_sensor_properties), NULL);
  g_dbus_proxy_call (sensor, "ClaimAccelerometer", NULL, G_DBUS_CALL_FLAGS_NONE, 3000, NULL, on_claimed, NULL);
}

static void
on_reset (GtkButton *button, gpointer data)
{
  steps = 0;
  refresh_count ();
}

static void
on_activate (GtkApplication *app, gpointer data)
{
  if (window) {
    gtk_window_present (GTK_WINDOW (window));
    return;
  }

  window = vibeos_window_new (app);
  gtk_window_set_title (GTK_WINDOW (window), _("Pedometer"));
  gtk_window_set_default_size (GTK_WINDOW (window), 360, 640);
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 20);
  gtk_widget_set_margin_top (box, 32);
  gtk_widget_set_margin_bottom (box, 32);
  gtk_widget_set_margin_start (box, 24);
  gtk_widget_set_margin_end (box, 24);

  GtkWidget *title = gtk_label_new (_("Today's activity"));
  gtk_widget_add_css_class (title, "vibeos-title-large");
  gtk_box_append (GTK_BOX (box), title);
  count_label = gtk_label_new ("0 steps");
  gtk_widget_add_css_class (count_label, "vibeos-display-large");
  gtk_widget_set_vexpand (count_label, TRUE);
  gtk_widget_set_valign (count_label, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (box), count_label);
  status_label = gtk_label_new (_("Starting motion sensor…"));
  gtk_label_set_wrap (GTK_LABEL (status_label), TRUE);
  gtk_widget_add_css_class (status_label, "vibeos-body-medium");
  gtk_box_append (GTK_BOX (box), status_label);
  GtkWidget *reset = vibeos_text_button_new (_("Reset today"));
  g_signal_connect (reset, "clicked", G_CALLBACK (on_reset), NULL);
  gtk_box_append (GTK_BOX (box), reset);
  vibeos_window_set_content (GTK_WINDOW (window), box);
  gtk_window_present (GTK_WINDOW (window));

  g_dbus_proxy_new_for_bus (G_BUS_TYPE_SYSTEM, G_DBUS_PROXY_FLAGS_NONE, NULL, SENSOR_BUS, SENSOR_PATH, SENSOR_IF,
                            NULL, on_proxy_ready, NULL);
}

static void
on_startup (GApplication *app, gpointer data)
{
  vibeos_init_full (VIBEOS_INIT_SCALED_TEXT);
  settings = g_settings_new ("vibeos.Pedometer");
  g_autofree char *today = g_date_time_format (g_date_time_new_now_local (), "%F");
  g_autofree char *saved_day = g_settings_get_string (settings, "day");
  if (g_strcmp0 (today, saved_day) != 0) {
    g_settings_set_string (settings, "day", today);
    g_settings_set_uint (settings, "steps", 0);
  }
  steps = g_settings_get_uint (settings, "steps");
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
  if (sensor)
    g_dbus_proxy_call (sensor, "ReleaseAccelerometer", NULL, G_DBUS_CALL_FLAGS_NONE, 1000, NULL, NULL, NULL);
  g_clear_object (&sensor);
  g_clear_object (&settings);
  return status;
}
