project('vibeos-photo-editor', 'c', version: '1.0', meson_version: '>= 1.0',
        default_options: ['warning_level=2', 'c_std=gnu11', 'buildtype=release'])
add_project_arguments('-Wno-unused-parameter', '-Wno-missing-field-initializers',
                      '-DGETTEXT_PACKAGE="vibeos-photo-editor"',
                      '-DLOCALEDIR="@0@"'.format(get_option('prefix') / get_option('localedir')), language: 'c')

gnome = import('gnome')
i18n = import('i18n')
datadir = get_option('prefix') / get_option('datadir')
bindir = get_option('prefix') / get_option('bindir')
deps = [dependency('gtk4', version: '>= 4.14'), dependency('gdk-pixbuf-2.0'), dependency('vibeos-1')]
executable('vibeos-photo-editor', 'main.c', dependencies: deps, install: true)

i18n.merge_file(input: 'data/vibeos.PhotoEditor.desktop.in', output: 'vibeos.PhotoEditor.desktop', type: 'desktop',
                po_dir: 'po', install: true, install_dir: datadir / 'applications')
configure_file(input: 'data/vibeos.PhotoEditor.service.in', output: 'vibeos.PhotoEditor.service',
               configuration: {'bindir': bindir}, install_dir: datadir / 'dbus-1/services')
install_data('data/vibeos.PhotoEditor.svg', install_dir: datadir / 'icons/hicolor/scalable/apps')
gnome.post_install(gtk_update_icon_cache: true, update_desktop_database: true)
subdir('po')
