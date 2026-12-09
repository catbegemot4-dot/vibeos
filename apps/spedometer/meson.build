project('vibeos-pedometer', 'c', version: '1.0', meson_version: '>= 1.0',
        default_options: ['warning_level=2', 'c_std=gnu11', 'buildtype=release'])
add_project_arguments('-Wno-unused-parameter', '-Wno-missing-field-initializers',
                      '-DGETTEXT_PACKAGE="vibeos-pedometer"',
                      '-DLOCALEDIR="@0@"'.format(get_option('prefix') / get_option('localedir')), language: 'c')

gnome = import('gnome')
i18n = import('i18n')
datadir = get_option('prefix') / get_option('datadir')
bindir = get_option('prefix') / get_option('bindir')
deps = [dependency('gtk4', version: '>= 4.14'), dependency('vibeos-1')]
executable('vibeos-pedometer', 'main.c', dependencies: deps, install: true)

i18n.merge_file(input: 'data/vibeos.Pedometer.desktop.in', output: 'vibeos.Pedometer.desktop', type: 'desktop',
                po_dir: 'po', install: true, install_dir: datadir / 'applications')
configure_file(input: 'data/vibeos.Pedometer.service.in', output: 'vibeos.Pedometer.service',
               configuration: {'bindir': bindir}, install_dir: datadir / 'dbus-1/services')
install_data('data/vibeos.Pedometer.svg', install_dir: datadir / 'icons/hicolor/scalable/apps')
install_data('data/vibeos.Pedometer.gschema.xml', install_dir: datadir / 'glib-2.0/schemas')
gnome.post_install(glib_compile_schemas: true, gtk_update_icon_cache: true, update_desktop_database: true)
subdir('po')
