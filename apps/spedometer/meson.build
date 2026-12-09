project('vibeos-pedometer', 'c', version: '1.0', meson_version: '>= 1.0',
        default_options: ['warning_level=2', 'c_std=gnu11', 'buildtype=release'])
add_project_arguments('-Wno-unused-parameter', '-Wno-missing-field-initializers',
                      '-DGETTEXT_PACKAGE="vibeos-pedometer"',
                      '-DLOCALEDIR="@0@"'.format(get_option('prefix') / get_option('localedir')), language: 'c')

# GTK's acceleration detector uses this monitor library's system D-Bus API; math operations come from libm.
deps = [dependency('gtk4', version: '>= 4.14'), dependency('vibeos-1'), meson.get_compiler('c').find_library('m')]
executable('vibeos-pedometer', 'main.c', dependencies: deps, install: true)

i18n = import('i18n')
i18n.merge_file(input: 'data/vibeos.Pedometer.desktop.in', output: 'vibeos.Pedometer.desktop', type: 'desktop',
                po_dir: 'po', install: true, install_dir: get_option('datadir') / 'applications')
configure_file(input: 'data/vibeos.Pedometer.service.in', output: 'vibeos.Pedometer.service',
               configuration: {'bindir': get_option('prefix') / get_option('bindir')},
               install_dir: get_option('datadir') / 'dbus-1/services')
install_data('data/vibeos.Pedometer.svg', install_dir: get_option('datadir') / 'icons/hicolor/scalable/apps')
install_data('data/vibeos.Pedometer.gschema.xml', install_dir: get_option('datadir') / 'glib-2.0/schemas')
import('gnome').post_install(glib_compile_schemas: true, gtk_update_icon_cache: true, update_desktop_database: true)
subdir('po')
