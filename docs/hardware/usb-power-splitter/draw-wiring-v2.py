from PIL import Image,ImageDraw,ImageFont
from pathlib import Path
P=Path(__file__).resolve().parent
im=Image.new('RGB',(2200,1700),'#f4f6fb');d=ImageDraw.Draw(im)
R='#df343c';G='#278549';B='#236bda';K='#283344'
def text(x,y,s,n=25,c=K):d.text((x,y),s,font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',n),fill=c)
def rect(b,c,o=None,w=2,r=14):d.rounded_rectangle(b,r,fill=c,outline=o,width=w)
def wire(pts,c):d.line(pts,fill=c,width=8,joint='curve')
def port(x,y,label):
 rect((x,y,x+140,y+65),'#aab4c0','#536174',3,10);rect((x+12,y+17,x+128,y+48),'#263140',r=9);text(x,y+72,label,22)
def dot(x,y,c):d.ellipse((x-9,y-9,x+9,y+9),fill=c)
def plug(x,y,title):
 rect((x,y,x+340,y+175),'#146f52');text(x+14,y+12,title,22,'white')
 # Male shell points down into splitter socket; no female opening.
 rect((x+85,y+175,x+225,y+245),'#bbc3cc','#536174',3,9)
 rect((x+103,y+226,x+207,y+238),'#dfc586',r=3)
 for j,(s,c) in enumerate([('G',K),('D+',G),('D−',B),('V',R)]):
  xx=x+40+80*j;rect((xx-20,y+115,xx+20,y+166),'#c6b379',r=2);text(xx-20,y+80,s,22,'white')
 return [(x+40+80*j,y+166) for j in range(4)]
text(55,25,'ОБЩЕЕ ПИТАНИЕ 5 В + USB: НАГЛЯДНАЯ СХЕМА v2-alpha',42)
text(55,87,'Платы нарисованы условно. Фото-расположение USB-пятачков и CC пока НЕ подтверждено.',25)
# input board
text(55,155,'1. ВНЕШНИЙ ВХОД ПИТАНИЯ',28)
rect((75,215,460,450),'#bd3339');port(185,215,'USB-C female ← БП 5 В')
text(95,345,'Красный переходник',25,'white')
for x,s in [(135,'GND'),(380,'VBUS')]:
 d.ellipse((x-13,395,x+13,421),fill='#e1c78a');text(x-35,426,s,21)
text(165,485,'На фото: 2 × 5,1 кОм (512).',21);text(165,518,'CC1/CC2 и D+/D−: свободны.',21);text(165,551,'CC → GND: подтвердить прозвонкой.',19)
# opi board
text(1050,155,'2. ORANGE PI ZERO 2W',28)
rect((1070,215,2060,550),'#146bb1');
for x in [1095,2035]:
 for y in [240,525]:d.ellipse((x-12,y-12,x+12,y+12),fill='#e8cb7b')
rect((1430,300,1620,450),'#303d48');text(1470,350,'H618',30,'white')
port(1130,235,'USB host');port(1790,235,'Питание: не занимать')
text(1110,455,'GPIO, физические номера:',22,'white')
for j in range(20):
 for yy in [490,525]:d.ellipse((1115+j*43,yy-6,1127+j*43,yy+6),fill='#e9cb77')
text(1110,564,'Pin 2 = +5 В       Pin 6 = GND',25)
# power runs
wire([(380,408),(600,408),(600,650),(1121,650),(1121,525)],R);dot(600,650,R)
wire([(135,408),(135,610),(520,610),(520,695),(1207,695),(1207,525)],K);dot(520,695,K)
text(650,607,'Питание Orange Pi через GPIO',23,R)
# splitter board left lower
# Splitter title inside board
rect((90,950,740,1395),'#24272b')
for x in [120,710]: d.ellipse((x-12,1350,x+12,1374),fill='#d9c486')
port(150,960,'PWR');port(505,960,'USB');port(345,1290,'RPI4 → Switch')
text(145,1120,'USB / PWR SPLITTER',28,'white')
text(145,1175,'GND общая; USB VBUS',23,'#ffd67b');text(145,1210,'отделён от PWR / RPI4',23,'#ffd67b')
# plugs top of splitter
pg=plug(65,740,'Штекер → PWR');pu=plug(500,740,'Штекер → USB')
# connecting plugs to sockets visually
# Male plug above PWR socket.
# Male plug above USB socket.
# power to PWR plug
wire([(600,650),(450,650),(450,930),(345,930),(345,906)],R)
wire([(520,695),(30,695),(30,930),(105,930),(105,906)],K)
text(105,1045,'PWR: только V и G',22,'white'); text(165,1025,'PWR',21,'white'); text(520,1025,'USB',21,'white')
# source logical pads to plug right
rect((1120,800,2080,1060),'white','#93a2b6',2)
text(1145,820,'Задние USB-пятачки / линии TYPEC2 (USB1)',27)
text(1145,865,'Порядок ниже УСЛОВНЫЙ: не переносить его на плату!',23,'#b45100')
for j,(s,c) in enumerate([('GND',K),('D+',G),('D−',B),('VBUS',R)]):
 x=1210+j*220;d.ellipse((x-18,940,x+18,976),fill='#d8bd71');text(x-35,992,s,23)
 # different routing levels down and across
 dst=pu[j];level=1110+j*38
 wire([(x,976),(x,level),(dst[0],level),(dst[0],dst[1])],c)
text(1150,1250,'Для USB: D+ → D+, D− → D−, G → GND.',24)
text(1150,1290,'V → VBUS хоста; CC штекера ещё проверяем.',24)
# switch lower right
rect((1250,1380,2080,1550),'#363b45');rect((1330,1395,2000,1535),'#8eabc4');text(1470,1440,'NINTENDO SWITCH',30)
wire([(415,1395),(415,1510),(1250,1510)],'#8c98aa');text(610,1463,'Короткий USB-C кабель: питание + данные',23)
text(350,1360,'RPI4',22,'white')
text(55,1585,'Красный = +5 В     Тёмный = GND     Зелёный = D+     Синий = D−     Серый = готовый кабель/стык',24)
text(55,1630,'До подключения Switch: прозвонка сплиттера, проверка полярности и 5 В. Не подключать второй БП к Orange Pi.',23,'#a34400')
im.save(P/'wiring-v2-boards.png')
