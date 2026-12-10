/* VibeOS System Info provides a local device overview and small reproducible CPU/memory benchmarks. It reads standard
 * Linux procfs and uname data only; benchmarks run locally and no device details are sent anywhere. */
#include <vibeos.h>
#include <glib/gi18n.h>
#include <locale.h>
#include <sys/utsname.h>
#include <string.h>
#include <time.h>

#define APP_ID "vibeos.SystemInfo"

static GtkWidget *window;
static GtkWidget *results;
static GtkWidget *run_button;
static GtkWidget *status_label;
static const VibeosAboutInfo about_info = { .name = N_("System Info & Benchmark"), .icon_name = APP_ID };

static char *
read_text_file (const char *path)
{
  char *contents = NULL;
  if (!g_file_get_contents (path, &contents, NULL, NULL))
    return NULL;
  g_strstrip (contents);
  return contents;
}

static char *
read_os_name (void)
{
  g_autofree char *data = read_text_file ("/etc/os-release");
  if (!data)
    return g_strdup (_("Unknown Linux distribution"));
  g_auto (GStrv) lines = g_strsplit (data, "\n", -1);
  for (guint i = 0; lines[i]; i++) {
    if (g_str_has_prefix (lines[i], "PRETTY_NAME=")) {
      char *name = g_strdup (lines[i] + strlen ("PRETTY_NAME="));
      gsize len = strlen (name);
      if (len >= 2 && ((name[0] == '"' && name[len - 1] == '"') || (name[0] == '\'' && name[len - 1] == '\''))) {
        memmove (name, name + 1, len - 2);
        name[len - 2] = '\0';
      }
      return name;
    }
  }
  return g_strdup (_("Unknown Linux distribution"));
}

static char *
read_cpu_name (void)
{
  g_autofree char *data = read_text_file ("/proc/cpuinfo");
  if (!data)
    return g_strdup (_("CPU information unavailable"));
  g_auto (GStrv) lines = g_strsplit (data, "\n", -1);
  for (guint i = 0; lines[i]; i++) {
    char *value = strchr (lines[i], ':');
    if (value && (g_str_has_prefix (lines[i], "model name") || g_str_has_prefix (lines[i], "Hardware") ||
                  g_str_has_prefix (lines[i], "Processor"))) {
      value++;
      g_strstrip (value);
      return g_strdup (value);
    }
  }
  return g_strdup (_("CPU information unavailable"));
}

static char *
read_memory (void)
{
  g_autofree char *data = read_text_file ("/proc/meminfo");
  if (!data)
    return g_strdup (_("Memory information unavailable"));
  g_auto (GStrv) lines = g_strsplit (data, "\n", -1);
  guint64 total_kib = 0, available_kib = 0;
  for (guint i = 0; lines[i]; i++) {
    if (sscanf (lines[i], "MemTotal: %" G_GUINT64_FORMAT " kB", &total_kib) == 1) {}
    if (sscanf (lines[i], "MemAvailable: %" G_GUINT64_FORMAT " kB", &available_kib) == 1) {}
  }
  if (!total_kib)
    return g_strdup (_("Memory information unavailable"));
  return g_strdup_printf (_("%u MiB total · %u MiB available"), (guint) (total_kib / 1024),
                          (guint) (available_kib / 1024));
}

static void
append_info_row (GtkWidget *list, const char *title, const char *value)
{
  GtkWidget *row = vibeos_list_row_new ();
  vibeos_list_row_set_title (VIBEOS_LIST_ROW (row), title);
  vibeos_list_row_set_subtitle (VIBEOS_LIST_ROW (row), value && *value ? value : _("Not available"));
  gtk_box_append (GTK_BOX (list), row);
}

static GtkWidget *
make_info_page (void)
{
  struct utsname system;
  gboolean have_uname = uname (&system) == 0;
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_margin_top (box, 16);
  gtk_widget_set_margin_bottom (box, 24);
  gtk_widget_set_margin_start (box, 20);
  gtk_widget_set_margin_end (box, 20);
  GtkWidget *title = gtk_label_new (_("Device information"));
  gtk_widget_add_css_class (title, "vibeos-title-large");
  gtk_widget_set_halign (title, GTK_ALIGN_START);
  gtk_box_append (GTK_BOX (box), title);

  GtkWidget *list = vibeos_card_list_new ();
  g_autofree char *os = read_os_name ();
  g_autofree char *cpu = read_cpu_name ();
  g_autofree char *memory = read_memory ();
  append_info_row (list, _("Operating system"), os);
  append_info_row (list, _("Device architecture"), have_uname ? system.machine : NULL);
  append_info_row (list, _("Kernel"), have_uname ? system.release : NULL);
  append_info_row (list, _("Processor"), cpu);
  append_info_row (list, _("Memory"), memory);
  append_info_row (list, _("System"), have_uname ? system.sysname : NULL);
  gtk_box_append (GTK_BOX (box), list);
  return box;
}

static guint64
benchmark_primes (guint limit)
{
  guint64 count = 0;
  for (guint n = 2; n < limit; n++) {
    gboolean prime = TRUE;
    for (guint d = 2; d * d <= n; d++) {
      if (n % d == 0) { prime = FALSE; break; }
    }
    count += prime;
  }
  return count;
}

static gboolean
run_benchmark_idle (gpointer data)
{
  (void) data;
  gtk_widget_set_sensitive (run_button, FALSE);
  gtk_label_set_text (GTK_LABEL (status_label), _("Running local CPU test…"));
  gint64 start = g_get_monotonic_time ();
  guint64 primes = benchmark_primes (30000);
  double seconds = (g_get_monotonic_time () - start) / 1000000.0;
  g_autofree char *summary = g_strdup_printf (_("CPU test: %" G_GUINT64_FORMAT " primes below 30,000 in %.2f seconds"),
                                               primes, seconds);

  const gsize bytes = 8 * 1024 * 1024;
  guint8 *buffer = g_malloc (bytes);
  start = g_get_monotonic_time ();
  guint checksum = 0;
  for (guint pass = 0; pass < 8; pass++) {
    memset (buffer, pass, bytes);
    checksum += buffer[(pass * 7919) % bytes];
  }
  double memory_seconds = (g_get_monotonic_time () - start) / 1000000.0;
  g_free (buffer);
  g_autofree char *memory_result = g_strdup_printf (_("Memory test: wrote 64 MiB in %.3f seconds (check %u)"),
                                                     memory_seconds, checksum);
  gtk_label_set_text (GTK_LABEL (status_label), summary);
  GtkWidget *row = vibeos_list_row_new ();
  vibeos_list_row_set_title (VIBEOS_LIST_ROW (row), _("Latest result"));
  vibeos_list_row_set_subtitle (VIBEOS_LIST_ROW (row), memory_result);
  gtk_box_append (GTK_BOX (results), row);
  gtk_widget_set_sensitive (run_button, TRUE);
  return G_SOURCE_REMOVE;
}

static void
on_run_benchmark (GtkButton *button, gpointer data)
{
  gtk_label_set_text (GTK_LABEL (status_label), _("Preparing benchmark…"));
  g_idle_add (run_benchmark_idle, NULL);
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
  if (window) { gtk_window_present (GTK_WINDOW (window)); return; }
  window = vibeos_window_new (app);
  gtk_window_set_title (GTK_WINDOW (window), _("System Info & Benchmark"));
  vibeos_layout_get_for_window (GTK_WINDOW (window));

  GtkWidget *root = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *tabs = vibeos_nav_bar_new ();
  GtkWidget *stack = vibeos_page_stack_new ();
  GtkWidget *info = make_info_page ();
  GtkWidget *bench = gtk_box_new (GTK_ORIENTATION_VERTICAL, 16);
  gtk_widget_set_margin_top (bench, 20);
  gtk_widget_set_margin_bottom (bench, 24);
  gtk_widget_set_margin_start (bench, 20);
  gtk_widget_set_margin_end (bench, 20);
  GtkWidget *bench_title = gtk_label_new (_("Performance tests"));
  gtk_widget_add_css_class (bench_title, "vibeos-title-large");
  gtk_widget_set_halign (bench_title, GTK_ALIGN_START);
  gtk_box_append (GTK_BOX (bench), bench_title);
  GtkWidget *description = gtk_label_new (_("Runs a short CPU prime calculation and memory-write test locally. Scores depend on power mode and temperature."));
  gtk_label_set_wrap (GTK_LABEL (description), TRUE);
  gtk_widget_add_css_class (description, "vibeos-body-medium");
  gtk_box_append (GTK_BOX (bench), description);
  run_button = vibeos_text_button_new (_("Run benchmark"));
  g_signal_connect (run_button, "clicked", G_CALLBACK (on_run_benchmark), NULL);
  gtk_box_append (GTK_BOX (bench), run_button);
  status_label = gtk_label_new (_("No benchmark run yet"));
  gtk_label_set_wrap (GTK_LABEL (status_label), TRUE);
  gtk_widget_set_halign (status_label, GTK_ALIGN_START);
  gtk_box_append (GTK_BOX (bench), status_label);
  results = vibeos_card_list_new ();
  gtk_box_append (GTK_BOX (bench), results);

  vibeos_page_stack_add (VIBEOS_PAGE_STACK (stack), info, "device", _("Device"));
  vibeos_page_stack_add (VIBEOS_PAGE_STACK (stack), bench, "speed", _("Benchmark"));
  gtk_widget_set_vexpand (stack, TRUE);
  gtk_box_append (GTK_BOX (root), stack);
  gtk_box_append (GTK_BOX (root), tabs);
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
  return g_application_run (G_APPLICATION (app), argc, argv);
}
