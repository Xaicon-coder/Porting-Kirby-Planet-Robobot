import torch,torch.nn.functional as F,numpy as np,re
class Net:
    def __init__(s,base):
        L=open(base+'.param').read().split('\n')[2:]; b=open(base+'.bin','rb').read(); p=0; s.ops=[]
        def raw(n):
            nonlocal p; a=np.frombuffer(b,'<f4',n,p).copy(); p+=4*n; return torch.from_numpy(a)
        def fl(n):
            nonlocal p; t=int.from_bytes(b[p:p+4],'little'); p+=4
            if t==0x01306B47:
                a=np.frombuffer(b,'<f2',n,p).astype('f4'); p+=(2*n+3)//4*4; return torch.from_numpy(a)
            assert t==0,hex(t); return raw(n)
        for l in L:
            f=l.split()
            if not f: continue
            t,ni,no=f[0],int(f[2]),int(f[3]); I=f[4:4+ni]; O=f[4+ni:4+ni+no]
            P=dict(x.split('=') for x in f[4+ni+no:]); w=None
            if t=='Convolution':
                n=int(P['0']);k=int(P['1']);sz=int(P['6']); w=(fl(sz).view(n,-1,k,k),raw(n) if P.get('5')=='1' else None)
            elif t=='PReLU': w=raw(int(P['0']))
            s.ops.append((t,I,O,P,w))
        assert p==len(b),(p,len(b))
        s.last={}
        for i,o in enumerate(s.ops):
            for x in o[1]: s.last[x]=i
    @torch.inference_mode()
    def __call__(s,x):
        v={}
        for i,(t,I,O,P,w) in enumerate(s.ops):
            a=[v[k] for k in I]
            if t=='Input': r=x
            elif t=='Split': r=a[0]
            elif t=='Convolution':
                r=F.conv2d(a[0],w[0],w[1],padding=int(P.get('4',0)))
                if P.get('9')=='2': r=F.leaky_relu(r,float(P['-23310'].split(',')[1]))
            elif t=='PReLU': r=F.prelu(a[0],w)
            elif t=='Concat': r=torch.cat(a,1)
            elif t=='BinaryOp':
                op=int(P.get('0',0)); y=float(P.get('2',0)) if P.get('1')=='1' else a[1]
                r=a[0]+y if op==0 else a[0]*y if op==2 else 1/0
            elif t=='Eltwise': r=sum(float(c)*q for c,q in zip(P['-23301'].split(',')[1:],a)) if '-23301' in P else sum(a)
            elif t=='Interp': r=F.interpolate(a[0],scale_factor=float(P['1']),mode={1:'nearest',2:'bilinear'}[int(P['0'])])
            elif t=='PixelShuffle': r=F.pixel_shuffle(a[0],int(P['0']))
            else: raise Exception(t+str(P))
            for o in O: v[o]=r
            for k in I:
                if s.last.get(k)==i: v.pop(k,None)
        return r
