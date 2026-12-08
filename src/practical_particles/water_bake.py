"""Rebuild water_splash.inl. Development only: numpy, scipy and numba.

3D free-surface position-based fluids, density projection with poly6 kernels,
XSPH viscosity, a fixed wet floor and gravity in metres per second squared.
The original simulation is baked into the AEX for bounded, seekable playback.
"""
from pathlib import Path
import numpy as np
from numba import njit
from scipy.spatial import cKDTree

SPACING = 0.009
H = SPACING * 2.05
DT = 1.0 / 384
FRAMES = 65
OFFSETS = np.array([(a,b,c) for a in (-1,0,1) for b in (-1,0,1) for c in (-1,0,1)], np.int32)
REST = sum((1-(a*a+b*b+c*c)*(SPACING/H)**2)**3
           for a in range(-2,3) for b in range(-2,3) for c in range(-2,3)
           if (a*a+b*b+c*c)*(SPACING/H)**2 < 1)

def particles(oblique):
    rng = np.random.default_rng(17 + oblique)
    pos, vel = [], []
    for j in range(8):
        for i in range(-15,16):
            for k in range(-11,12):
                if (i/15)**2+(k/11)**2 > 1 + .08*np.sin(k*.51+i*.68): continue
                pos.append(np.array([i+.19*(j%2), j+.55, k+.23*(j%2)])*SPACING)
                vel.append([0,0,0])
    for j in range(-8,9):
        for i in range(-8,9):
            for k in range(-7,8):
                if (i/6.7)**2+(j/8.15)**2+(k/5.8)**2 > 1+.10*np.sin(i*.5+k*.6): continue
                x = i*SPACING + (.078 if oblique else -.011) + .13*j*SPACING
                pos.append([x, .205+j*SPACING, k*SPACING])
                vel.append([-.87 if oblique else .18,-1.18 if oblique else -1.42,-.038])
    pos = np.array(pos) + rng.uniform(-.12*SPACING,.12*SPACING,(len(pos),3))
    return pos.astype(np.float32), np.array(vel,np.float32)

@njit(cache=True)
def contacts(p, neighbors, H=H):
    nx,ny,nz = 82,42,65
    heads = np.full((nx,ny,nz), -1, np.int32)
    cells = np.empty_like(p, dtype=np.int32)
    links = np.empty(len(p), np.int32)
    for i in range(len(p)):
        x = max(1,min(nx-2,int(p[i,0]/H + nx/2)))
        y = max(1,min(ny-2,int(p[i,1]/H + 2)))
        z = max(1,min(nz-2,int(p[i,2]/H + nz/2)))
        cells[i,0],cells[i,1],cells[i,2] = x,y,z
        links[i],heads[x,y,z] = heads[x,y,z],i
    counts=np.zeros(len(p),np.int32)
    for i in range(len(p)):
        x,y,z=cells[i]
        for off in OFFSETS:
            j=heads[x+off[0],y+off[1],z+off[2]]
            while j >= 0:
                dx,dy,dz=p[i,0]-p[j,0],p[i,1]-p[j,1],p[i,2]-p[j,2]
                if i!=j and dx*dx+dy*dy+dz*dz < (1.17*H)**2 and counts[i]<neighbors.shape[1]:
                    neighbors[i,counts[i]]=j
                    counts[i]+=1
                j=links[j]
    return counts

@njit(cache=True)
def step(p,v,neighbors,bow_time=-1.0,H=H):
    old=p.copy()
    energy=.5*np.sum(v*v)+9.81*np.sum(p[:,1])
    v[:,1] -= 9.81*DT
    p += DT*v
    for i in range(len(p)):
        p[i,1]=max(.0035,p[i,1])
    counts=contacts(p,neighbors,H)
    lambdas=np.zeros(len(p),np.float32)
    corrections=np.zeros_like(p)
    for iteration in range(4):
        for i in range(len(p)):
            density=1./REST
            gx,gy,gz,grad2=0.,0.,0.,0.
            for k in range(counts[i]):
                j=neighbors[i,k]
                x,y,z=p[i,0]-p[j,0],p[i,1]-p[j,1],p[i,2]-p[j,2]
                q=max(0.,1-(x*x+y*y+z*z)/(H*H))
                density+=q*q*q/REST
                scale=-6*q*q/(H*H*REST)
                a,b,c=scale*x,scale*y,scale*z
                gx+=a; gy+=b; gz+=c; grad2+=a*a+b*b+c*c
            # The one-sided pressure constraint prevents compression and
            # allows the free surface to separate at atmospheric pressure.
            lambdas[i]=-max(0.,density-1.)/(grad2+gx*gx+gy*gy+gz*gz+500.)
        for i in range(len(p)):
            gx,gy,gz=0.,0.,0.
            for k in range(counts[i]):
                j=neighbors[i,k]
                x,y,z=p[i,0]-p[j,0],p[i,1]-p[j,1],p[i,2]-p[j,2]
                q=max(0.,1-(x*x+y*y+z*z)/(H*H))
                scale=-6*q*q*(lambdas[i]+lambdas[j]-.0000008*q**4)/(H*H*REST)
                gx+=scale*x;gy+=scale*y;gz+=scale*z
            corrections[i,0],corrections[i,1],corrections[i,2]=gx,gy,gz
        p+=corrections
        for i in range(len(p)):
            # A shallow basin keeps the liquid supporting the impact in shot.
            p[i,1]=max(.0035,p[i,1])
            r=np.sqrt(p[i,0]**2+(1.22*p[i,2])**2)
            if bow_time>=0:
                # Moving submerged prow. Project penetrating parcels to the
                # hull on each pressure iteration; hull motion supplies work.
                cx=-.36+1.95*bow_time
                cy=.042-.020*np.sin(min(bow_time,.45)*8.)
                cz=.012*np.sin(bow_time*13.)
                dx,dy,dz=p[i,0]-cx,p[i,1]-cy,p[i,2]-cz
                q=(dx/.122)**2+(dy/.071)**2+(dz/.078)**2
                if q<1. and q>1.e-9:
                    gx,gy,gz=dx/.122**2,dy/.071**2,dz/.078**2
                    grad2=gx*gx+gy*gy+gz*gz
                    k=min((1.-q)/(2.*grad2+1.e-9),SPACING/(np.sqrt(grad2)+1.e-9))
                    p[i,0]+=k*gx;p[i,1]=max(.0035,p[i,1]+k*gy);p[i,2]+=k*gz
            elif r>.150 and p[i,1]<.068:
                p[i,0]*=.150/r; p[i,2]*=.150/r
    v=(p-old)/DT
    for i in range(len(p)):
        speed=np.sqrt(v[i,0]**2+v[i,1]**2+v[i,2]**2)
        if speed>3.1:
            v[i]*=3.1/speed
            if bow_time>=0:p[i]=old[i]+DT*v[i]
    smooth=v.copy()
    for i in range(len(p)):
        for k in range(counts[i]):
            j=neighbors[i,k]
            x,y,z=p[i,0]-p[j,0],p[i,1]-p[j,1],p[i,2]-p[j,2]
            q=max(0.,1-(x*x+y*y+z*z)/(H*H))
            f=.17*q*q*q/REST
            for axis in range(3): smooth[i,axis]+=f*(v[j,axis]-v[i,axis])
        if p[i,1]<.004:
            smooth[i,0]*=.975; smooth[i,2]*=.975
    # The stationary basin does no work. Eliminate energy gained through
    # discrete unilateral constraints instead of letting late spray explode.
    available=max(0.,energy-9.81*np.sum(p[:,1]))
    kinetic=.5*np.sum(smooth*smooth)
    if bow_time<0 and kinetic>available and kinetic>1.e-8:
        smooth*=np.sqrt(available/kinetic)
    return smooth

def bake(oblique):
    p,v=particles(oblique)
    neighbors=np.empty((len(p),88),np.int32)
    frames=[]
    for frame in range(FRAMES):
        if frame:
            for _ in range(6): v=step(p,v,neighbors)
        frames.append(p.copy())
    data=np.stack(frames)
    # Fixed spatial quantization, 10 bits/axis, biased signed X,Z. End points
    # remain identifiable through topology changes and can interpolate on seeks.
    q=np.rint((data+np.array([.82,0,.82]))/.00161).clip(0,1023).astype(np.uint32)
    packed=q[:,:,0]+(q[:,:,1]<<10)+(q[:,:,2]<<20)
    for i,frame in enumerate(data):
        n=cKDTree(frame).query_ball_point(frame,H,return_length=True)
        occupancy=np.asarray((n>=3)*1+(n>=9)*1+(n>=16)*1,np.uint32)
        packed[i] |= occupancy<<30
    alphabet='0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#$%&()*+,-./:;<=>@[]^_'
    assert len(alphabet)==85
    lut=np.frombuffer(alphabet.encode(),np.uint8)
    chars=np.stack([lut[(packed//(85**i))%85] for i in range(5)],axis=-1)
    lines=[f'inline constexpr int count{oblique}={len(p)};',f'inline constexpr const char* trajectory{oblique}[]={{']
    for row in chars:
        raw=row.tobytes().decode()
        lines.append(''.join('"'+raw[a:a+540]+'"\n' for a in range(0,len(raw),540))+',')
    return '\n'.join(lines)+'\n};\n'

if __name__ == '__main__':
    output=Path(__file__).with_name('water_splash.inl')
    output.write_text('// Generated with water_bake.py; positions sampled at 64 Hz.\n'+bake(0)+bake(1),encoding='ascii')
