#!/usr/bin/python3 -I
# make-vibeos-pack.py OUTDIR GLYPHDIR: the "VibeOS" icon pack for the VibeOS launcher, free to redistribute.
#
# Each icon is a Material Symbols Rounded glyph (Google, Apache-2.0; GLYPHDIR holds <name>_fill1_48px.svg, the glyphs
# the gnome-free pack uses), a Font Awesome Free one ("fa/<name>": fontawesome/<name>.svg beside this script, CC BY
# 4.0) or one drawn for this pack ("own/<name>": own/<name>.svg, filling its box as a Font Awesome glyph does), on a
# squircle tile in the app's colour: white on a coloured tile, coloured on a white one.
# The tile is the launcher's own squircle at TILE of the canvas. --apps REPO GLYPHDIR writes each mapped app icon.
import glob
import json
import math
import os
import re
import sys

import cairo
import gi
gi.require_version("Rsvg", "2.0")
from gi.repository import Rsvg
from PIL import Image, ImageFilter

APPS = len(sys.argv) == 4 and sys.argv[1] == "--apps"
if len(sys.argv) != (4 if APPS else 3):
    sys.exit("make-vibeos-pack.py OUTDIR GLYPHDIR | --apps REPO GLYPHDIR")
OUT, GLYPHS = sys.argv[-2], sys.argv[-1]
FA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fontawesome")
OWN = os.path.join(os.path.dirname(os.path.abspath(__file__)), "own")
PX = 256
SS = 4
TILE = 0.891
EM = 0.73
FA_EM = 40 / 48
EXP = 4
SHADOW = (3 / 192, 0.5 / 192, 0.22)
SCALE = 0.70
WHITE = "#FFFFFF"

# drawable: glyph, tile background, foreground glyph colour, optional lens.
ICONS = {
    "phone": ("fa/phone", "#51D392", WHITE),
    "messaging": ("fa/comment", ("#08CBDD", "#0B93E1"), WHITE),
    "contacts": ("person", "#008BFF", WHITE),
    "browser": ("public", ("#41BFFA", "#1895F7", "diagonal"), WHITE),
    "camera": ("fa/camera", "#B71C1C", WHITE, ("#000000", 256, 288, 144)),
    "calendar": ("calendar_month", WHITE, "#1E88E5"),
    "clock": ("schedule", WHITE, "#454444"),
    "compass": ("explore", "#243048", WHITE),
    "calculator": ("calculate", ("#3F48D2", "#333AD4"), WHITE),
    "settings": ("settings", "#425D74", WHITE),
    "weather": ("partly_cloudy_day", "#FCAD08", WHITE),
    "files": ("folder", ("#FFA823", "#FFB923"), WHITE),
    "terminal": ("own/terminal", "#243048", WHITE),
    "gallery": ("photo_library", ("#1FAFEB", "#2945CA"), WHITE),
    "documents": ("description", "#4385F3", WHITE),
    "video": ("play_circle", WHITE, "#0D47A1"),
    "store": ("fa/bag-shopping", ("#4FD1A5", "#0F7A6B", "diagonal"), WHITE),
    "android": ("android", "#3DDC84", WHITE),
    "maps": ("map", "#009F55", WHITE),
    "music": ("music_note", ("#FAFBF5", "#F9F7F8"), "#0079B1"),
    "notes": ("edit_note", ("#F4C100", "#F4A300"), WHITE),
    "recorder": ("mic", "#2368FB", WHITE),
    "dictate": ("speech_to_text", "#7C4DFF", WHITE),
    "email": ("mail", ("#2AB7E1", "#2C92E3", "diagonal"), WHITE),
    "download": ("download", "#099DFF", WHITE),
    "installer": ("fa/box-open", "#A0673A", WHITE),
    "pedometer": ("own/pedometer", "#008B8B", WHITE),
    "photoeditor": ("own/photo-editor", ("#6750A4", "#4F378B"), WHITE),
}
MAP = {
    "vibeos.Dialer.desktop": "phone", "org.gnome.Calls.desktop": "phone",
    "vibeos.Messaging.desktop": "messaging", "sm.puri.Chatty.desktop": "messaging",
    "vibeos.Contacts.desktop": "contacts", "org.gnome.Contacts.desktop": "contacts",
    "vibeos.Browser.desktop": "browser", "org.gnome.Epiphany.desktop": "browser", "firefox-esr.desktop": "browser",
    "vibeos.Camera.desktop": "camera", "org.gnome.Snapshot.desktop": "camera",
    "vibeos.Calendar.desktop": "calendar", "org.gnome.Calendar.desktop": "calendar",
    "vibeos.Clock.desktop": "clock", "org.gnome.clocks.desktop": "clock",
    "vibeos.Compass.desktop": "compass",
    "vibeos.Calculator.desktop": "calculator", "org.gnome.Calculator.desktop": "calculator",
    "vibeos.Settings.desktop": "settings", "org.gnome.Settings.desktop": "settings",
    "vibeos.Weather.desktop": "weather", "org.gnome.Weather.desktop": "weather",
    "vibeos.Files.desktop": "files", "org.gnome.Nautilus.desktop": "files",
    "vibeos.Dictate.desktop": "dictate", "vibeos.Installer.desktop": "installer",
    "vibeos.Terminal.desktop": "terminal", "org.gnome.Console.desktop": "terminal",
    "org.gnome.Ptyxis.desktop": "terminal", "org.gnome.Loupe.desktop": "gallery",
    "org.gnome.Papers.desktop": "documents", "org.gnome.Evince.desktop": "documents",
    "org.gnome.Showtime.desktop": "video", "org.gnome.Totem.desktop": "video", "mpv.desktop": "video",
    "vibeos.Software.desktop": "store", "org.gnome.Software.desktop": "store",
    "vibeos.Pedometer.desktop": "pedometer", "vibeos.PhotoEditor.desktop": "photoeditor",
    "vibeos.BootAndroid.desktop": "android", "Waydroid.desktop": "android", "org.gnome.Maps.desktop": "maps",
    "org.gnome.Music.desktop": "music", "com.github.neithern.g4music.desktop": "music",
    "org.gnome.TextEditor.desktop": "notes", "org.gnome.SoundRecorder.desktop": "recorder",
    "org.gnome.Geary.desktop": "email", "org.gnome.Evolution.desktop": "email",
}

# The existing rendering helpers and CLI below are retained unchanged.
