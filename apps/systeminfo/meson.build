project('vibeos-systeminfo', 'c', version: '1.0', meson_version: '>= 1.0',
        default_options: ['warning_level=2', 'c_std=gnu11', 'buildtype=release'])
add_project_arguments('-Wno-unused-parameter', '-Wno-missing-field-initializers',
                      '-DGETTEXT_PACKAGE="vibeos-systeminfo"',
                      '-DLOCALEDIR="@0@"'.format(get_option('prefix') / get_option('localedir')), language: 'c')

gnome = import('gnome')
i18n = import('i18n')
deps = [dependency('gtk4', version: '>= 4.14'), dependency('vibeos-1')]
executable('vibeos-systeminfo', 'main.c', dependencies: deps, install: true)
i18n.merge_file(input: 'data/vibeos.SystemInfo.desktop.in', output: 'vibeos.SystemInfo.desktop', type: 'desktop',
                po_dir: 'po', install: true, install_dir: get_option('datadir') / 'applications')
configure_file(input: 'data/vibeos.SystemInfo.service.in', output: 'vibeos.SystemInfo.service',
               configuration: {'bindir': get_option('prefix') / get_option('bindir')},
               install_dir: get_option('datadir') / 'dbus-1/services')
install_data('data/vibeos.SystemInfo.svg', install_dir: get_option('datadir') / 'icons/hicolor/scalable/apps')
gnome.post_install(gtk_update_icon_cache: true, update_desktop_database: true)
subdir('po')
