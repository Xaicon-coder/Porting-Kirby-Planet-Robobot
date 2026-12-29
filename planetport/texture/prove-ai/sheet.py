# contact sheet: bicubic | Y for textures with their names
import glob,os,numpy as np,sys
from PIL import Image,ImageDraw
fr,tag=sys.argv[1:3];ims=[]
for f in sorted(glob.glob(f'tex/{fr}/*_m0.src'),key=os.path.getsize,reverse=True)[:int(sys.argv[3])]:
    b=os.path.basename(f)[:-4];w,h=map(int,b.split('_')[1].split('x'))
    s=Image.fromarray(np.fromfile(f,'u1').reshape(h,w,4)[:,:,:3]).resize((w*4,h*4),Image.BICUBIC)
    y=Image.fromarray(np.fromfile(f'{tag}/{fr}/{b}.x4','u1').reshape(h*4,w*4,4)[:,:,:3])
    k=320/max(w*4,h*4);sz=(int(w*4*k),int(h*4*k));im=Image.new('RGB',(650,345));im.paste(s.resize(sz),(0,20));im.paste(y.resize(sz),(325,20));ImageDraw.Draw(im).text((2,2),b,fill='white');ims.append(im)
S=Image.new('RGB',(1950,345*((len(ims)+2)//3)))
for i,m in enumerate(ims):S.paste(m,(650*(i%3),345*(i//3)))
S.save('sheet.png')
