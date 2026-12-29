import sys
from PIL import Image
fr,scr,x,y,w,h=sys.argv[1],sys.argv[2],*map(int,sys.argv[3:7]);T=sys.argv[7:]
im=Image.new('RGB',(w*len(T),h))
for i,t in enumerate(T): im.paste(Image.open(f'/tmp/d/{t}_{fr}{scr}_hires.png').convert('RGB').crop((x,y,x+w,y+h)),(w*i,0))
im.save('cmp3.png')
