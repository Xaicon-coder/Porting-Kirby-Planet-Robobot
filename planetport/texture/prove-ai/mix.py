# mix.py frame S k outdir
import sys,glob,os,numpy as np,torch,torch.nn.functional as F
fr,S,k,out=sys.argv[1],float(sys.argv[2]),float(sys.argv[3]),sys.argv[4]
e0,e1=(float(v) for v in (sys.argv[5:7] or (.04,.12)))
MODEL=sys.argv[7] if len(sys.argv)>7 else 'realesr-animevideov3-x4'
os.makedirs(f'/tmp/ai/{out}/{fr}',exist_ok=True)
def pad(x,w,P=3):
    ix=[]
    for n,m in((x.shape[3],w&3),(x.shape[2],w>>2)):
        i=np.arange(-P,n+P)
        if m==1:i%=n
        elif m==2:i%=2*n;i=np.where(i>=n,2*n-1-i,i)
        else:i=i.clip(0,n-1)
        ix.append(torch.from_numpy(i))
    return x[:,:,ix[1]][:,:,:,ix[0]]
def up(x,w,mode):
    y=F.interpolate(pad(x,w),scale_factor=4,mode=mode,align_corners=False);return y[:,:,12:-12,12:-12]
SL=float(os.environ.get('SL','-1'));IT=int(os.environ.get('IT','1'))
sm=lambda x,a,b:(lambda t:t*t*(3-2*t))(((x-a)/(b-a)).clamp(0,1))
T=(.05,.15)
for f in glob.glob(f'/tmp/ai/tex/{fr}/*.src'):
    b=os.path.basename(f)[:-4];_,d,fm,w,m=b.split('_');W,H=map(int,d.split('x'));w=int(w[1:])
    if m=='m1': continue   # letters keep their network
    x=torch.from_numpy(np.fromfile(f,'u1').reshape(H,W,4).copy()).permute(2,0,1)[None].float()/255
    a=torch.from_numpy(np.fromfile(f'/tmp/ai/raw/{MODEL}/{fr}/{b}.x4','u1').reshape(H*4,W*4,4).copy()).permute(2,0,1)[None].float()/255
    base=up(x,w,'bicubic').clamp(0,1)
    e=(F.avg_pool2d(a,4)-x).abs();e=torch.cat([e[:,:3].amax(1,keepdim=True).expand(-1,3,-1,-1),e[:,3:]],1)
    e=F.avg_pool2d(pad(e,w,1),3,1)
    E=up(e,w,'bilinear');cov=int(fm[1:])==5 or 7<=int(fm[1:])<=11
    g=S*(1-torch.cat([sm(E[:,:3],*(T if cov else (e0,e1))),sm(E[:,3:],*T)],1))
    o=base+(a-base)*g
    if SL>=0:
        q=pad(x,w,1);hi=F.interpolate(F.max_pool2d(q,3,1),scale_factor=4);lo=F.interpolate(-F.max_pool2d(-q,3,1),scale_factor=4)
        m=SL*(hi-lo);o=torch.maximum(torch.minimum(o,hi+m),lo-m)
    K=k
    if 'K2' in os.environ:
        r0,r1,k2=map(float,os.environ['K2'].split(','));q=pad(x,w,1)
        rg=F.max_pool2d(q,3,1)+F.max_pool2d(-q,3,1);rg=torch.cat([rg[:,:3].amax(1,keepdim=True).expand(-1,3,-1,-1),rg[:,3:]],1)
        t=up(rg,w,'bilinear');K=k+(k2-k)*sm(t,r0,r1)
    for _ in range(IT if k else 0): o=(o+K*up(x-F.avg_pool2d(o,4),w,'bilinear')).clamp(0,1)
    (o[0].permute(1,2,0).contiguous().numpy()*255+.5).astype('u1').tofile(f'/tmp/ai/{out}/{fr}/{b}.x4')
