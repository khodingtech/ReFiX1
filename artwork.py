"""Generate original indexed Win32 resources and an illustrative layout preview."""
from PIL import Image,ImageDraw,ImageFont
import sys
B='#050609'; W='#f5f5f2'; G='#a6ef31'; C='#24baff'; Y='#ffcb29'; R='#ff3949'; M='#97a3b4'; L='#46505e'; F='#11161f'
glyphs=dict(zip('ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/-+.%',[
'0e11111f111111','1e11111e11111e','0f10101010100f','1e11111111111e','1f10101e10101f','1f10101e101010','0f10101711110f','1111111f111111','1f04040404041f','0702020212120c','11121418141211','1010101010101f','111b1515111111','11191513111111','0e11111111110e','1e11111e101010','0e11111115120d','1e11111e141211','0f10100e01011e','1f040404040404','1111111111110e','11111111110a04','1111111515150a','11110a040a1111','11110a04040404','1f01020408101f',
'0e11131519110e','040c040404040e','1e01010e10101f','1e01010e01011e','02060a121f0202','1f10101e01011e','0e10101e11110e','1f010204080808','0e11110e11110e','0e11110f01010e','01010204081010','0000001f000000','0004041f040400','00000000000606','19190204081313']))
def sprite(x,y,rows,w,s,c,bold=0):
 for j,row in enumerate(rows):
  for i in range(w):
   if row & (1<<(w-i-1)):d.rectangle((x+i*s,y+j*s,x+i*s+s-1+bold,y+j*s+s-1),c)
def text(x,y,t,c=W,s=2,bold=0):
 for a in t:
  if a!=' ':sprite(x,y,bytes.fromhex(glyphs[a]),5,s,c,bold)
  x+=6*s+bold
def box(x,y,w,h,c,fill=B):
 a=x+w-1;b=y+h-1
 d.polygon([(x+6,y),(a-6,y),(a,y+6),(a,b-6),(a-6,b),(x+6,b),(x,b-6),(x,y+6)],fill,c,2)
def save(name):im.convert('P',palette=Image.Palette.ADAPTIVE,colors=64).save(name)
alien=[0x104,0x88,0x1fc,0x3fe,0x6fb,0x7ff,0x5fd,0x104,0x38e]
im=Image.new('RGB',(704,632),B);d=ImageDraw.Draw(im)
text(24,20,'REFIX',W,6,2);text(214,20,'1',C,6,2)
text(271,24,'//',C,4);text(331,24,'PIXEL MODE',G,4,1)
sprite(617,17,alien,11,5,G)
for x,y,c in [(590,15,C),(675,46,Y),(604,54,R),(672,10,G)]:text(x,y,'+',c,1)
text(26,78,'USB MEDIA STUDIO',M)
for i,c in enumerate([W,G,C,R,Y]):d.rectangle((234+i*18,79,244+i*18,89),c)
d.line((450,85,520,85),L,2)
text(536,78,'V0.4',W)
for x in [607,633,659]:sprite(x,78,[54,127,127,127,62,28,8],7,2,R)
box(24,112,656,268,L)
for y,t in [(129,'01  TARGET USB'),(202,'02  OPERATION'),(275,'03  SOURCE IMAGE')]:text(43,y,t,G)
for y,w in [(151,470),(224,618),(297,470)]:box(43,y,w,36,L,F)
text(44,349,'+',Y)
box(24,393,656,108,L)
text(44,408,'HASH',C)
box(107,402,554,28,L,F)
d.rectangle((44,437,660,489),F)
text(25,518,'PROGRESS',W)
save('panel.bmp')
panel=im
im=Image.new('RGB',(240,672),B);d=ImageDraw.Draw(im)
buttons=[(148,36,'REFRESH',C),(148,36,'BROWSE',C),(200,48,'CHECKSUMS',W),(152,48,'CANCEL',R),(240,48,'START',C)]
for i,(w,h,t,c) in enumerate(buttons):
 for j in range(3):
  y=i*120+j*40 if i<2 else 240+(i-2)*144+j*48
  if j==2:c='#647080'
  solid=(i==4 and j==0) or (i!=4 and j==1)
  ink=B if solid else c
  box(0,y,w,h,c,c if solid else B)
  s=3 if i==4 else 2
  text((w-len(t)*6*s)//2+(18 if i==4 else 0),y+(h-7*s)//2,t,ink,s,1 if i==4 else 0)
  if i==4:sprite(55,y+14,[8,12,14,15,14,12,8],4,3,ink)
save('actions.bmp')
atlas=im
im=Image.new('RGB',(64,64),B);d=ImageDraw.Draw(im)
sprite(10,14,alien,11,4,G)
im.save('pixel.ico',sizes=[(16,16),(32,32),(64,64)])
if '--preview' in sys.argv:
 im=panel;d=ImageDraw.Draw(im)
 for i,(x,y) in enumerate([(521,151),(521,297),(24,565),(276,565),(440,565)]):
  w,h=buttons[i][:2];a=[0,120,240,480,528][i]
  im.paste(atlas.crop((0,a,w,a+h)),(x,y))
 font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf',14)
 for x,y,t,c in [(53,160,'Select a removable drive',M),(53,233,'Write disk image / hybrid ISO + verify',W),(53,306,'Choose a local image',M),(67,347,'Start erases all data on the selected disk.',Y),(118,407,'Expected checksum (optional)',M),(54,446,'Image details and checksums appear here.',M),(25,540,'No eligible USB found. You can still check image hashes.',W)]:
  d.text((x,y),t,c,font)
 for x,y in [(488,166),(636,239)]:d.polygon([(x,y),(x+10,y),(x+5,y+5)],C)
 for i in range(32):d.rectangle((140+i*15,518,151+i*15,531),L)
 d.text((644,515),'0%',G,font)
 d.rectangle((332,72,435,97),B,G)
 d.text((370,76),'LOG',G,font)
 im.save('layout.png')
