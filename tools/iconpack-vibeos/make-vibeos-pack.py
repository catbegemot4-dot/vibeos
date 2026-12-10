#!/usr/bin/python3 -I
# make-vibeos-pack.py: renders launcher pack PNGs or the selected VibeOS app SVG icons.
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
HERE = os.path.dirname(os.path.abspath(__file__))
FA, OWN = os.path.join(HERE, "fontawesome"), os.path.join(HERE, "own")
PX, SS, TILE, EM, FA_EM, EXP = 256, 4, .891, .73, 40 / 48, 4
SHADOW, SCALE, WHITE = (3 / 192, .5 / 192, .22), .70, "#FFFFFF"

# Entries are glyph, background, foreground, and optional camera-lens overlay.
ICONS = {
 "phone":("fa/phone","#51D392",WHITE), "messaging":("fa/comment",("#08CBDD","#0B93E1"),WHITE),
 "contacts":("person","#008BFF",WHITE), "browser":("public",("#41BFFA","#1895F7","diagonal"),WHITE),
 "camera":("fa/camera","#B71C1C",WHITE,("#000000",256,288,144)), "calendar":("calendar_month",WHITE,"#1E88E5"),
 "clock":("schedule",WHITE,"#454444"), "compass":("explore","#243048",WHITE),
 "calculator":("calculate",("#3F48D2","#333AD4"),WHITE), "settings":("settings","#425D74",WHITE),
 "weather":("partly_cloudy_day","#FCAD08",WHITE), "files":("folder",("#FFA823","#FFB923"),WHITE),
 "terminal":("own/terminal","#243048",WHITE), "gallery":("photo_library",("#1FAFEB","#2945CA"),WHITE),
 "documents":("description","#4385F3",WHITE), "video":("play_circle",WHITE,"#0D47A1"),
 "store":("fa/bag-shopping",("#4FD1A5","#0F7A6B","diagonal"),WHITE), "android":("android","#3DDC84",WHITE),
 "maps":("map","#009F55",WHITE), "music":("music_note",("#FAFBF5","#F9F7F8"),"#0079B1"),
 "notes":("edit_note",("#F4C100","#F4A300"),WHITE), "recorder":("mic","#2368FB",WHITE),
 "dictate":("speech_to_text","#7C4DFF",WHITE), "email":("mail",("#2AB7E1","#2C92E3","diagonal"),WHITE),
 "download":("download","#099DFF",WHITE), "installer":("fa/box-open","#A0673A",WHITE),
 "pedometer":("own/pedometer","#008B8B",WHITE),
 "photoeditor":("own/photo-editor",("#6750A4","#4F378B"),WHITE),
}
MAP = {
 "vibeos.Dialer.desktop":"phone", "org.gnome.Calls.desktop":"phone",
 "vibeos.Messaging.desktop":"messaging", "sm.puri.Chatty.desktop":"messaging",
 "vibeos.Contacts.desktop":"contacts", "org.gnome.Contacts.desktop":"contacts",
 "vibeos.Browser.desktop":"browser", "org.gnome.Epiphany.desktop":"browser", "firefox-esr.desktop":"browser",
 "vibeos.Camera.desktop":"camera", "org.gnome.Snapshot.desktop":"camera",
 "vibeos.Calendar.desktop":"calendar", "org.gnome.Calendar.desktop":"calendar",
 "vibeos.Clock.desktop":"clock", "org.gnome.clocks.desktop":"clock", "vibeos.Compass.desktop":"compass",
 "vibeos.Calculator.desktop":"calculator", "org.gnome.Calculator.desktop":"calculator",
 "vibeos.Settings.desktop":"settings", "org.gnome.Settings.desktop":"settings",
 "vibeos.Weather.desktop":"weather", "org.gnome.Weather.desktop":"weather",
 "vibeos.Files.desktop":"files", "org.gnome.Nautilus.desktop":"files", "vibeos.Dictate.desktop":"dictate",
 "vibeos.Installer.desktop":"installer", "vibeos.Terminal.desktop":"terminal",
 "org.gnome.Console.desktop":"terminal", "org.gnome.Ptyxis.desktop":"terminal",
 "org.gnome.Loupe.desktop":"gallery", "org.gnome.Papers.desktop":"documents", "org.gnome.Evince.desktop":"documents",
 "org.gnome.Showtime.desktop":"video", "org.gnome.Totem.desktop":"video", "mpv.desktop":"video",
 "vibeos.Software.desktop":"store", "org.gnome.Software.desktop":"store",
 "vibeos.Pedometer.desktop":"pedometer", "vibeos.PhotoEditor.desktop":"photoeditor",
 "vibeos.BootAndroid.desktop":"android", "Waydroid.desktop":"android", "org.gnome.Maps.desktop":"maps",
 "org.gnome.Music.desktop":"music", "com.github.neithern.g4music.desktop":"music",
 "org.gnome.TextEditor.desktop":"notes", "org.gnome.SoundRecorder.desktop":"recorder",
 "org.gnome.Geary.desktop":"email", "org.gnome.Evolution.desktop":"email",
}

def rgb(color):
    color=color.lstrip("#")
    return tuple(int(color[i:i+2],16)/255 for i in (0,2,4))

def to_pil(surface):
    surface.flush()
    return Image.frombuffer("RGBA",(surface.get_width(),surface.get_height()),bytes(surface.get_data()),"raw","BGRa",0,1).copy()

def squircle(cr,c,cy,r):
    for i in range(513):
        t=i/512*2*math.pi; x,y=math.cos(t),math.sin(t)
        point=(c+ r*math.copysign(abs(x)**(2/EXP),x), cy+r*math.copysign(abs(y)**(2/EXP),y))
        (cr.move_to if i==0 else cr.line_to)(*point)
    cr.close_path()

def paint(bg,lo,hi):
    if isinstance(bg,str): return cairo.SolidPattern(*rgb(bg))
    grad=cairo.LinearGradient(lo,lo,hi,hi) if len(bg)==3 else cairo.LinearGradient(0,lo,0,hi)
    grad.add_color_stop_rgb(0,*rgb(bg[0])); grad.add_color_stop_rgb(1,*rgb(bg[1]))
    return grad

def tile(bg):
    n=PX*SS; c,r=n/2,n*TILE/2; dy,blur,alpha=SHADOW
    shadow=cairo.ImageSurface(cairo.FORMAT_ARGB32,n,n); cr=cairo.Context(shadow)
    squircle(cr,c,c+dy*n,r); cr.set_source_rgba(0,0,0,alpha); cr.fill()
    image=to_pil(shadow).filter(ImageFilter.GaussianBlur(blur*n))
    surface=cairo.ImageSurface(cairo.FORMAT_ARGB32,n,n); cr=cairo.Context(surface)
    squircle(cr,c,c,r); cr.set_source(paint(bg,c-r,c+r)); cr.fill(); image.alpha_composite(to_pil(surface))
    return image.resize((PX,PX),Image.LANCZOS)

def rect(x,y,w,h):
    result=Rsvg.Rectangle(); result.x,result.y,result.width,result.height=x,y,w,h; return result

def source_for(name,fg):
    if name.startswith(("fa/","own/")):
        folder,base=name.split("/",1)
        with open(os.path.join(FA if folder=="fa" else OWN,base+".svg")) as f: svg=f.read()
        return svg.replace('fill="currentColor"','fill="%s"'%fg),True
    with open(os.path.join(GLYPHS,name+"_fill1_48px.svg")) as f: svg=f.read()
    return svg.replace("<svg ",'<svg fill="%s" '%fg,1),False

def glyph(name,fg,lens=None):
    svg,is_own=source_for(name,fg); size=PX*TILE*EM*(FA_EM if is_own else 1)
    handle=Rsvg.Handle.new_from_data(svg.encode()); surface=cairo.ImageSurface(cairo.FORMAT_ARGB32,PX,PX)
    handle.render_document(cairo.Context(surface),rect((PX-size)/2,(PX-size)/2,size,size))
    if lens:
        lc,cx,cy,r=lens; vb=[float(v) for v in re.search(r'viewBox="([^"]+)"',svg).group(1).replace(","," ").split()]
        unit=size/max(vb[2],vb[3]); off=(PX-size)/2
        cr=cairo.Context(surface); cr.arc(off+(cx-vb[0]+(max(vb[2],vb[3])-vb[2])/2)*unit,
                                        off+(cy-vb[1]+(max(vb[2],vb[3])-vb[3])/2)*unit,r*unit,0,2*math.pi)
        cr.set_source_rgb(*rgb(lc)); cr.fill()
    return to_pil(surface),svg,is_own

def icon(name,bg,fg,lens=None):
    image=tile(bg); glyph_image,_,_=glyph(name,fg,lens); image.alpha_composite(glyph_image); return image

def num(v): return ("%.2f"%v).rstrip("0").rstrip(".")

def app_svg(app,drawable):
    g,bg,fg,*lens=ICONS[drawable]; lens=lens[0] if lens else None
    _,src,is_own=glyph(g,fg,lens)
    c,r=PX/2,PX*TILE/2; points=[]
    for i in range(512):
        t=i/512*2*math.pi; x,y=math.cos(t),math.sin(t)
        points.append("%s %s"%(num(c+r*math.copysign(abs(x)**(2/EXP),x)),num(c+r*math.copysign(abs(y)**(2/EXP),y))))
    defs=""; fill=bg; lo,hi=c-r,c+r
    if not isinstance(bg,str):
        x1,y1,x2,y2=(lo,lo,hi,hi) if len(bg)==3 else (0,lo,0,hi)
        defs='<defs><linearGradient id="bg" gradientUnits="userSpaceOnUse" x1="%s" y1="%s" x2="%s" y2="%s"><stop offset="0" stop-color="%s"/><stop offset="1" stop-color="%s"/></linearGradient></defs>'%(num(x1),num(y1),num(x2),num(y2),bg[0],bg[1]); fill="url(#bg)"
    vb=re.search(r'viewBox="([^"]+)"',src).group(1); inner=re.search(r'<svg\b[^>]*>(.*)</svg>',src,re.S).group(1).strip()
    size=PX*TILE*EM*(FA_EM if is_own else 1); off=(PX-size)/2
    if lens:
        _,cx,cy,lr=lens; inner+='<circle cx="%s" cy="%s" r="%s" fill="%s"/>'%(num(cx),num(cy),num(lr),lens[0])
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 256 256">\n'
            '<path fill="%s" d="M%sZ"/>\n<svg x="%s" y="%s" width="%s" height="%s" viewBox="%s" fill="%s" overflow="visible">%s</svg>\n</svg>\n'
            %(fill,"L".join(points),num(off),num(off),num(size),num(size),vb,fg,inner))

def make_apps(repo):
    for desktop,drawable in sorted(MAP.items()):
        if not desktop.startswith("vibeos."): continue
        app=desktop[:-len(".desktop")]
        found=sorted(glob.glob(os.path.join(repo,"apps","*","data",app+".svg")))
        if len(found)!=1: continue
        with open(found[0],"w") as f: f.write(app_svg(app,drawable))
        print(os.path.relpath(found[0],repo),"<-",drawable)

if APPS:
    make_apps(OUT)
    sys.exit(0)
os.makedirs(os.path.join(OUT,"icons"),exist_ok=True)
for name,(g,bg,fg,*lens) in ICONS.items(): icon(g,bg,fg,lens[0] if lens else None).save(os.path.join(OUT,"icons",name+".png"),optimize=True)
tile(WHITE).save(os.path.join(OUT,"icons","iconback.png"),optimize=True)
with open(os.path.join(OUT,"pack.json"),"w") as f: json.dump({"id":"vibeos","title":"VibeOS","scale":SCALE,"shape":"squircle","iconback":["iconback"],"iconmask":[],"iconupon":[]},f,indent=1)
with open(os.path.join(OUT,"gnome-map.json"),"w") as f: json.dump(MAP,f,indent=1,sort_keys=True)
with open(os.path.join(OUT,"appfilter.json"),"w") as f: json.dump({},f)
print(len(ICONS),"icons in",OUT)
