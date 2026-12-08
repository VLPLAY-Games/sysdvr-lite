from PIL import Image,ImageDraw,ImageFont
from pathlib import Path
P=Path(__file__).resolve().parent
im=Image.new('RGB',(2200,2720),'#f4f6fb');d=ImageDraw.Draw(im)
R='#df343c';G='#278549';B='#236bda';K='#283344'
def text(x,y,s,n=25,c=K):d.text((x,y),s,font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',n),fill=c)
def rect(b,c,o=None,w=2,r=14):d.rounded_rectangle(b,r,fill=c,outline=o,width=w)
def wire(pts,c):d.line(pts,fill=c,width=8,joint='curve')
def port(x,y,label):
 rect((x,y,x+140,y+65),'#aab4c0','#536174',3,10);rect((x+12,y+17,x+128,y+48),'#263140',r=9);text(x,y+72,label,22)
def dot(x,y,c):d.ellipse((x-9,y-9,x+9,y+9),fill=c)
def plug(x,y,title):
 rect((x,y,x+340,y+175),'#146f52');text(x+14,y+120,title,22,'white')
 # Male shell points down into splitter socket; no female opening.
 rect((x+85,y+175,x+225,y+245),'#bbc3cc','#536174',3,9)
 rect((x+103,y+226,x+207,y+238),'#dfc586',r=3)
 for j,(s,c) in enumerate([('G',K),('D+',G),('D−',B),('V',R)]):
  xx=x+40+80*j;rect((xx-20,y+6,xx+20,y+46),'#c6b379',r=2);text(xx-20,y+58,s,22,'white')
 return [(x+40+80*j,y+6) for j in range(4)]
text(55,25,'SHARED 5 V POWER + USB: WIRING v2-alpha',42)
text(55,87,'Bottom pad map confirmed by owner continuity checks. Plug CC wiring remains unverified.',25)
# input board
text(55,155,'1. EXTERNAL POWER INPUT',28)
rect((75,215,460,450),'#bd3339');port(185,215,'USB-C socket ← 5 V PSU')
text(95,345,'Power breakout',25,'white')
for x,s in [(135,'GND'),(380,'VBUS')]:
 d.ellipse((x-13,395,x+13,421),fill='#e1c78a');text(x-35,426,s,21)
text(165,485,'Photo: 2 × 5.1 kΩ (512).',21);text(165,518,'CC1/CC2, D+/D−: no wires.',21);text(165,551,'Verify CC → GND with a meter.',19)
# opi board
text(1050,155,'2. ORANGE PI ZERO 2W',28)
rect((1070,215,2060,550),'#146bb1');
for x in [1095,2035]:
 for y in [240,525]:d.ellipse((x-12,y-12,x+12,y+12),fill='#e8cb7b')
rect((1430,345,1620,450),'#303d48');text(1470,375,'H618',30,'white')
port(1130,235,'USB0: outer');port(1340,235,'USB1: HOST');port(1790,235,'HDMI')
text(1110,455,'GPIO: physical pin numbers',22,'white')
for j in range(20):
 for yy in [490,525]:d.ellipse((1115+j*43,yy-6,1127+j*43,yy+6),fill='#e9cb77')
text(1110,564,'Pin 2 = +5 V       Pin 6 = GND',25)
# power runs
wire([(380,408),(600,408),(600,650),(1121,650),(1121,525)],R);dot(600,650,R)
wire([(135,408),(135,610),(520,610),(520,695),(1207,695),(1207,525)],K);dot(520,695,K)
text(650,607,'Orange Pi power via GPIO',23,R)
# splitter board left lower
# Splitter title inside board
rect((90,950,740,1395),'#24272b')
for x in [120,710]: d.ellipse((x-12,1350,x+12,1374),fill='#d9c486')
port(150,960,'PWR');port(505,960,'USB');port(345,1290,'RPI4 → Switch')
text(145,1120,'USB / PWR SPLITTER',28,'white')
text(145,1175,'Common GND; USB VBUS',23,'#ffd67b');text(145,1210,'separate from PWR / RPI4',23,'#ffd67b')
# plugs top of splitter
pg=plug(65,740,'Male plug → PWR');pu=plug(500,740,'Male plug → USB')
# connecting plugs to sockets visually
# Male plug above PWR socket.
# Male plug above USB socket.
# power to PWR plug
wire([(600,650),(345,650),pg[3]],R)
wire([(520,695),(105,695),pg[0]],K)
text(105,1045,'PWR: V and G only',22,'white'); text(165,1025,'PWR',21,'white'); text(520,1025,'USB',21,'white')
# source logical pads to plug right
rect((1120,800,2080,1060),'white','#93a2b6',2)
text(1145,820,'Rear USB pads / TYPEC2 (USB1) signals',27)
text(1145,865,'Functional connections; exact solder locations are shown below.',23,'#b45100')
for j,(s,c) in enumerate([('GND',K),('D+',G),('D−',B),('VBUS',R)]):
 x=1210+j*220;d.ellipse((x-18,940,x+18,976),fill='#d8bd71');text(x-35,992,s,23)
 # different routing levels down and across
 dst=pu[j];level=1110+j*38
 lane=880+j*45;approach=704+j*10
 if j != 3: wire([(x,976),(x,level),(lane,level),(lane,approach),(dst[0],approach),dst],c)
 else: text(x-65,1080,'V: HOLD',22,R)
text(1150,1250,'USB: D+ → D+, D− → D−, G → GND.',24)
text(1150,1290,'USB plug V: leave unwired until CC is verified.',24)
# switch lower right
rect((1250,1380,2080,1550),'#363b45');rect((1330,1395,2000,1535),'#8eabc4');text(1470,1440,'NINTENDO SWITCH',30)
wire([(415,1395),(415,1510),(1250,1510)],'#8c98aa');text(610,1463,'Short USB-C cable: power + data',23)
text(350,1360,'RPI4',22,'white')
text(55,1585,'Red = +5 V     Dark = GND     Green = D+     Blue = D−     Grey = cable / connector',24)
text(55,1630,'Before connecting Switch: verify splitter routing, polarity and 5 V. Do not attach a second PSU to Orange Pi.',23,'#a34400')
# Factory bottom-side placement drawing: geometry only, no net assignment.
rect((55,1700,2145,2670),'white','#93a2b6',2)
text(85,1720,'SOLDER PAD MAP - bottom view, verified on owner board',30)
text(85,1765,'GPIO at top; square pin 1 at top-right. This view is mirrored relative to the top.',23)
bot=Image.open(P/'assets/opi-v1.1.1-bottom-placement.png').convert('RGB')
bot.thumbnail((1080,520));im.paste(bot,(85,1820))
# Coordinates in the cropped factory artwork; A-D are local illustration labels.
scale=bot.width/1600
for label,px,py,c in [('A: +5V',574,879,R),('B: GND',558,959,K),('C: D+',846,986,G),('D: D-',920,986,B)]:
 xx=85+(px-300)*scale; yy=1820+(py-300)*scale
 d.ellipse((xx-18,yy-18,xx+18,yy+18),outline=c,width=4)
 text(xx-30,yy+(25 if label.startswith(('B','D')) else -58),label,21,c)
# Wires start at measured physical pad centers, not a symbolic row.
def pad_xy(px,py): return (85+(px-300)*scale,1820+(py-300)*scale)
text(1200,1820,'SOLDER DIRECTLY TO THESE PADS',25)
text(1200,1870,'Green: left horizontal pad -> D+',23,G)
text(1200,1910,'Blue: right horizontal pad -> D-',23,B)
text(1200,1950,'Dark: lower vertical pad -> G',23,K)
text(1200,1990,'Red upper pad: +5 V reference only.',23,R)
contacts=plug(1500,2110,'Male plug -> splitter USB')
for (px,py),idx,c,level in [((558,959),0,K,2430),((846,986),1,G,2470),((920,986),2,B,2510)]:
 start=pad_xy(px,py); dst=contacts[idx]
 # Approach rear solder pads from above; each route has its own lane.
 lane=1200+idx*75; approach=2050+idx*18
 wire([start,(start[0],level),(lane,level),(lane,approach),(dst[0],approach),dst],c)
 dot(*start,c)
text(90,2560,'BOTTOM VIEW: GPIO above; USB sockets below. Same orientation as owner photo.',23)
text(90,2610,'USB1 socket stays unused after soldering. Do not connect a second USB device there.',23,'#a34400')
text(1510,2410,'V: leave unwired pending CC check.',22,R)
text(1510,2450,'Metal plug points down;',21)
text(1510,2480,'solder pads are at the rear.',21)
im.save(P/'wiring-v2-boards.png')
