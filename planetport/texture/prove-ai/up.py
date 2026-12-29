# up.py frame model outtag strength backproj
import sys,glob,os,time;sys.path.insert(0,'/tmp/ai')
import torch,torch.nn.functional as F,numpy as np
from ncnn import Net
fr,model=sys.argv[1:3]; torch.set_num_threads(2)
net=Net('/tmp/ai/mod/'+model)
P=96
def pad(x,w):
    ix=[]
    for n,m in((x.shape[3],w&3),(x.shape[2],w>>2)):
        i=np.arange(-P,n+P)
        if m==1:i%=n
        elif m==2:i%=2*n;i=np.where(i>=n,2*n-1-i,i)
        else:i=i.clip(0,n-1)
        ix.append(torch.from_numpy(i))
    return x[:,:,ix[1]][:,:,:,ix[0]]
def fill(c,a):
    m=(a>0.02).float();c=c*m
    for _ in range(4):
        k=F.avg_pool2d(F.pad(m,(1,)*4),3,1)*9;s=F.avg_pool2d(F.pad(c*m,(1,)*4),3,1)*9
        n=(m==0)&(k>0);c=torch.where(n,s/k.clamp(min=1),c);m=torch.where(n,torch.ones_like(m),m)
    return c
t=time.time();px=0;os.makedirs(f'/tmp/ai/raw/{model}/{fr}',exist_ok=True)
for f in glob.glob(f'/tmp/ai/tex/{fr}/*.src'):
    b=os.path.basename(f)[:-4];_,d,fm,w,_=b.split('_');W,H=map(int,d.split('x'));fm=int(fm[1:]);w=int(w[1:])
    x=torch.from_numpy(np.fromfile(f,'u1').reshape(H,W,4).copy()).permute(2,0,1)[None].float()/255
    a=x[:,3:];cov=fm==5 or 7<=fm<=11
    ops=[x[:,:1].expand(-1,3,-1,-1)] if cov else [x[:,:3]]
    flat=a.min()==a.max()
    if not flat: ops.append(a.expand(-1,3,-1,-1))
    if cov and x[:,:1].min()==x[:,:1].max(): ops[0]=None
    r=[]
    for o in ops:
        if o is None: r.append(None);continue
        y=net(pad(o,w));px+=W*H;r.append(y[:,:,P*4:-P*4,P*4:-P*4])
    A=r[1].mean(1,keepdim=True) if len(r)>1 else a[0,0,0,0].expand(1,1,H*4,W*4)
    C=(x[0,0,0,0].expand(1,3,H*4,W*4) if r[0] is None else r[0].mean(1,keepdim=True).expand(-1,3,-1,-1) if cov else r[0])
    o=torch.cat([C,A],1).clamp(0,1)[0].permute(1,2,0).contiguous().numpy()
    (o*255+.5).astype('u1').tofile(f'/tmp/ai/raw/{model}/{fr}/{b}.x4')
print(fr,model,round(time.time()-t,1),'s',px)
