from pathlib import Path
import trimesh as tm
from PIL import Image,ImageDraw,ImageFont
P=Path(__file__).resolve().parent
W,H=2400,1230;im=Image.new('RGB',(W,H),'#f3f6fa');d=ImageDraw.Draw(im)
def txt(x,y,s,n=24,c='#243347'):d.text((x,y),s,font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',n),fill=c)
txt(40,25,'v2-alpha / 22 mm — TOP VIEW, LID REMOVED, BY LAYER',39)
txt(40,85,'Same scale. Front (HDMI + power) at the top; Switch cable exits at the bottom.',26)
base=tm.load(P/'base.stl');scale=9.7
for panel in range(3):
 cx=400+panel*800;cy=490
 def xy(x,y):return cx+x*scale,cy-y*scale
 def rect(x0,y0,x1,y1,color,outline='#26384b',width=2):
  a,b=xy(x0,y1);c,e=xy(x1,y0);d.rectangle((a,b,c,e),fill=color,outline=outline,width=width)
 def label(x,y,s,n=20,c='white'):
  a,b=xy(x,y);txt(a,b,s,n,c)
 txt(cx-340,160,['1. Lower boards','2. Orange Pi above','3. Layer overlay'][panel],30)
 # orthographic top rendering of real shell mesh, horizontal/angled faces only
 tris=sorted(zip(base.triangles,base.face_normals),key=lambda q:q[0][:,2].mean())
 for tri,n in tris:
  if n[2]<.05:continue
  color=tuple(int(v*(.65+.35*max(n[2],0))) for v in (155,182,194))
  d.polygon([xy(x,y) for x,y,z in tri],fill=color)
 # lower tier boards; no component geometry claimed
 if panel!=1:
  rect(-29.7,-19,.3,6,'#30363e');label(-28,1,'SPLITTER',19);label(-28,-3,'30 × 25',19)
  for xx in [-22.2,-7.2]:
   rect(xx-4.5,4,xx+4.5,8,'#adb6c2')
   rect(xx-4.7,8,xx+4.7,18.3,'#7c9f8c')
  rect(-19.2,-22,-10.2,-17,'#adb6c2');label(-29,-24,'→ Switch',20,'#243347')
  rect(7.8,6.4,29.4,19.2,'#b94348');label(10,14,'POWER',18);label(10,10,'21.6 × 12.8',16)
  rect(14.1,16,23.1,23,'#b1b9c4')
 # upper PCB overlay
 if panel in [1,2]:
  if panel==2:
   overlay=Image.new('RGBA',im.size,(0,0,0,0));od=ImageDraw.Draw(overlay)
   a,b=xy(-32.5,15);c,e=xy(32.5,-15);od.rectangle((a,b,c,e),fill=(25,111,181,65),outline=(20,81,135,255),width=4)
   im=Image.alpha_composite(im.convert('RGBA'),overlay).convert('RGB');d=ImageDraw.Draw(im)
  else:
   rect(-32.5,-15,32.5,15,'#276eaa');rect(-6,-5,6,6,'#303a45');label(-4,2,'H618',18)
  # host sockets positioned from original 3mf openings; shell depth approximate
  for xx in [-21.55,-8.94]:rect(xx-4.5,12,xx+4.5,20.5,'#b3bbc5')
  rect(14.05,12,26.3,22,'#b3bbc5');label(14.5,25,'HDMI',18,'#243347')
  for xx in [-29,29]:
   for yy in [-11.5,11.5]:
    a,b=xy(xx,yy);d.ellipse((a-11,b-11,a+11,b+11),fill='#e7cc83',outline='#394c60',width=2);d.ellipse((a-5,b-5,a+5,b+5),fill='#eef3f6')
  if panel==1:
   for j in range(20):
    for yy in [-10.8,-13.3]:
     a,b=xy(-24.1+j*2.54,yy);d.ellipse((a-3,b-3,a+3,b+3),fill='#d8bd70')
   label(-23,5,'ORANGE PI',25)
 # Lid hold-down footprints, shown projected with lid removed.
 for xx,yy in [(-26.2,-16.5),(-3.2,-16.5),(10.2,16.9),(27.0,16.9)]:
  a,b=xy(xx,yy);d.ellipse((a-24,b-24,a+24,b+24),outline=('#26886b' if yy<0 else '#e59a21'),width=4)
 txt(cx-345,965,'Orange: lid hold-downs; green: retaining caps.',20,'#ad6500')
 # captions
 y=800
 lines=[['Splitter PCB: z = 4.6 mm.','Power PCB: z = 4.4 mm.','Green areas: plug clearance.'],['Orange Pi PCB: z = 11.4 mm.','PCB slips onto four locating pegs.','Held down by the lid (removed here).'],['Blue area: Orange Pi outline.','Both lower boards sit underneath.','Data wires run from pads to USB.']][panel]
 for j,line in enumerate(lines):txt(cx-345,y+j*43,line,24)
txt(40,1020,'Case footprint: 69 × 44 mm. Lower boards and connectors are approximate envelopes, not detailed 3D models.',25)
txt(40,1065,'Power input and HDMI share one side. The Switch cable exits on the opposite side.',25)
txt(40,1120,'Fit prototype: actual components, solder, antenna and wire bends still need physical verification.',24,'#a34f00')
im.save(P/'top-layer-views.png')
