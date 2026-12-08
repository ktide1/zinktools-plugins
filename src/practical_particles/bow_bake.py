"""Generate the Harbour Bow Fan particle cache. Positions are in metres."""
from pathlib import Path
import numpy as np
from scipy.spatial import cKDTree
from scipy.ndimage import gaussian_filter
from water_bake import step, DT

def bake():
    rng=np.random.default_rng(690)
    spacing=.0072
    grid=np.mgrid[-28:29,0:9,-15:16].reshape(3,-1).T
    i,j,k=grid.T
    grid=grid[((i/29)**2+(k/16)**2<1.) & (j<7.15+.86*np.sin(.38*k+.18*i)+.54*np.cos(.42*i-.28*k))]
    p=((grid+[0,.55,0]+rng.uniform(-.20,.20,grid.shape))*spacing).astype('f')
    v=np.zeros_like(p)
    v[:,2]=.125*np.sin(37*p[:,0]+26*p[:,2])
    v[:,0]=.09*np.sin(29*p[:,2]-17*p[:,0])
    neighbors=np.empty((len(p),88),np.int32)
    frames=[]
    for k in range(81):
        frames.append(p.copy())
        for s in range(4):v=step(p,v,neighbors,(4*k+s+1)*DT,spacing*2.05)
    data=np.stack(frames)
    # Reconstruct a continuous 3D density field for the coherent liquid.
    # Sparse scanline storage keeps decoding bounded to two adjacent frames.
    nx,ny,nz=152,66,78
    cell=.005
    origin=np.array([-.27,.0,-.195])
    body=[];offsets=[]
    for f in data:
        offsets.append(len(body))
        field=np.zeros((nz,ny,nx),dtype=np.float32)
        coord=(f-origin)/cell
        idx=np.floor(coord).astype(int);frac=coord-idx
        for dx in (0,1):
            for dy in (0,1):
                for dz in (0,1):
                    x,y,z=(idx+[dx,dy,dz]).T
                    weight=np.prod(np.where([dx,dy,dz],frac,1-frac),axis=1)
                    ok=(x>=0)&(x<nx)&(y>=0)&(y<ny)&(z>=0)&(z<nz)
                    np.add.at(field,(z[ok],y[ok],x[ok]),weight[ok])
        field=gaussian_filter(field,(1.12,1.12,1.12),mode='constant')
        q=np.clip(field*1400*(spacing/.009)**3,0,255).astype('uint8')
        for row in q.reshape(-1,nx):
            nonzero=np.flatnonzero(row>=9)
            if len(nonzero):
                lo,hi=nonzero[0],nonzero[-1]+1
                body.extend((int(lo),int(hi-lo)));body.extend(row[lo:hi].tolist())
            else:body.extend((0,0))
    import base64
    bytecode=base64.b64encode(bytes(body)).decode('ascii')
    # Independent chunks avoid compiler limits on individual C++ literals.
    chunks=[bytecode[i:i+1024] for i in range(0,len(bytecode),1024)]
    lines=['inline constexpr int offsets[]={'+','.join(map(str,offsets))+'};',
           'inline constexpr const char* volume64[]={']
    lines+=['"'+c+'",' for c in chunks]+['};']
    Path(__file__).with_name('bow_density.inl').write_text('\n'.join(lines),encoding='ascii')
    keep=data[:,:,1].max(axis=0)>.045
    data=data[:,keep]
    q=np.rint((data+np.array([.82,0,.82]))/.00161).clip(0,1023).astype(np.uint32)
    packed=q[:,:,0]+(q[:,:,1]<<10)+(q[:,:,2]<<20)
    for i,f in enumerate(data):
        n=cKDTree(f).query_ball_point(f,spacing*2.05,return_length=True)
        packed[i]|=np.asarray((n>=3)*1+(n>=8)*1+(n>=17)*1,np.uint32)<<30
    lut=np.frombuffer(b'0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#$%&()*+,-./:;<=>@[]^_',np.uint8)
    chars=np.stack([lut[(packed//(85**i))%85] for i in range(5)],axis=-1)
    lines=[f'inline constexpr int count={data.shape[1]};','inline constexpr const char* frames[]={']
    for row in chars:
        raw=row.tobytes().decode()
        lines.append(''.join('"'+raw[i:i+550]+'"\n' for i in range(0,len(raw),550))+',')
    Path(__file__).with_name('bow_field.inl').write_text('\n'.join(lines)+'\n};\n',encoding='ascii')
    print('particles',data.shape[1],'peak heights',data[::8,:,1].max(axis=1))

if __name__=='__main__':bake()
