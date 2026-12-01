#!/usr/bin/env python3
"""Generate native-size grayscale glyphs; Pillow + DejaVu Sans Mono Bold."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
root=Path(__file__).resolve().parents[1]
chars=list(range(32,127))+[0x401]+list(range(0x410,0x450))+[0x451]
lines=['/* Native-size antialiased DejaVu Sans Mono Bold. */']
for key,w,h,size in [(2,14,27,22),(3,21,41,33),(4,28,54,44),(6,42,81,66)]:
 font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf',size)
 asc,_=font.getmetrics()
 lines.append(f'static const unsigned char smooth_{key}[][{w*h}] = {{')
 for c in chars:
  im=Image.new('L',(w,h));ImageDraw.Draw(im).text((0,asc),chr(c),font=font,fill=255,anchor='ls')
  lines.append('{'+','.join(map(str,im.getdata()))+'},')
 lines.append('};')
lines+=['static const unsigned char *smooth_glyph(unsigned c,int key,int *w,int *h) {',
 'unsigned i=c>=32 && c<=126?c-32:c==0x401?95:c>=0x410 && c<=0x44f?96+c-0x410:c==0x451?160:31;',
 'switch(key) {case 3:*w=21;*h=41;return smooth_3[i];case 4:*w=28;*h=54;return smooth_4[i];case 6:*w=42;*h=81;return smooth_6[i];default:*w=14;*h=27;return smooth_2[i];}}']
(root/'frame-tap/src/font_smooth.h').write_text('\n'.join(lines)+'\n')
