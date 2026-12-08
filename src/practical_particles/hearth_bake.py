"""Bake an original three-dimensional buoyant fire element for the offline renderer.
Development tool only. Requires NumPy, SciPy, OpenCV and Numba.
"""
from pathlib import Path
import cv2
import numpy as np
from numba import njit,prange,set_num_threads
from scipy.fft import dctn,idctn
from scipy.ndimage import maximum_filter,minimum_filter
from fire_bake import encode

# Grid order is vertical (positive upwards), horizontal, camera depth.
NY,NX,NZ=134,106,54
SCALE=1.6
RATE=48
DT=1/RATE
@njit(parallel=True,cache=True)
def transport(old,field,dt):
    ny,nx,nz,n=old.shape
    out=np.empty_like(old)
    for y in prange(ny):
        for x in range(nx):
            for z in range(nz):
                dy,dx,dz=field[y,x,z,0],field[y,x,z,1],field[y,x,z,2]
                yy=min(ny-1.001,max(0.,y-dt*dy));xx=min(nx-1.001,max(0.,x-dt*dx));zz=min(nz-1.001,max(0.,z-dt*dz))
                a,b,c=int(yy),int(xx),int(zz);fy,fx,fz=yy-a,xx-b,zz-c
                for i in range(n):
                    v=0.
                    for oy in range(2):
                        for ox in range(2):
                            w=(fy if oy else 1-fy)*(fx if ox else 1-fx)
                            v0=old[a+oy,b+ox,c,i];v1=old[a+oy,b+ox,c+1,i]
                            v+=w*(v0+(v1-v0)*fz)
                    out[y,x,z,i]=v
    return out

def run():
    set_num_threads(6);cv2.setNumThreads(1)
    y,x,z=np.mgrid[:NY,:NX,:NZ].astype('f')
    x-=NX*.50;z-=NZ*.5
    y/=SCALE;x/=SCALE;z/=SCALE
    h=np.zeros((NY,NX,NZ,5),'f')
    force=np.exp(-((y-4)/2.5)**2)
    disk=np.exp(-((x/17)**2+(z/8)**2)**2)
    wall=np.exp(-((y-3)/4.0)**2)*disk
    lamb=2*np.cos(np.pi*y*SCALE/NY)+2*np.cos(np.pi*(x*SCALE+NX*.5)/NX)+2*np.cos(np.pi*(z*SCALE+NZ*.5)/NZ)-6
    lamb[0,0,0]=1
    frames=[]
    for step in range((144+84)*2):
        t=step*DT
        ignition=.70+.15*np.sin(.21*x+3.8*t+.19*z)+.11*np.cos(.49*z-4.8*t)+.11*np.sin(.16*x+.52*z+2.2*t)
        # Independent fuel pockets across the hearth leave air channels between roots.
        pockets=(.55+.40*np.sin(x*.34+.21*z+.78*np.sin(2.5*t)))**1.4
        pockets*=.83+.17*np.cos(z*.39-.42*t)
        fineJet=.87+.13*np.sin(1.14*x+.68*z-7.3*t)*np.cos(.86*z+5.1*t)
        src=disk*force*ignition*(.23+1.10*pockets)*fineJet
        h[:,:,:,3]=np.maximum(h[:,:,:,3],src*1.26)
        h[:,:,:,4]=np.maximum(h[:,:,:,4],src*1.33)
        v,u,w,f,heat=np.moveaxis(h,3,0)
        # Buoyancy, source inflow and surrounding air. Source velocity varies
        # across the fuel bed, allowing neighbouring plumes to merge and split.
        v+=DT*(84*heat+wall*4*(10+8*ignition-v)+.46*(5-v))
        u+=DT*(wall*(28*np.sin(z*.24+t*3.1+x*.19)+9*np.cos(.82*x+4.7*t))-.46*u)
        w+=DT*(wall*23*np.sin(x*.33-t*2.36+z*.24)-.55*w)
        vx=np.gradient(v,axis=1);vz=np.gradient(v,axis=2)
        uy=np.gradient(u,axis=0);uz=np.gradient(u,axis=2)
        wy=np.gradient(w,axis=0);wx=np.gradient(w,axis=1)
        cx=wy-vz;cy=uz-wx;cz=vx-uy
        mag=np.sqrt(cx*cx+cy*cy+cz*cz)
        gy,gx,gz=np.gradient(mag);inv=1/(np.sqrt(gx*gx+gy*gy+gz*gz)+.0001)
        u+=DT*3.5*(gy*cz-gz*cy)*inv;v+=DT*3.5*(gz*cx-gx*cz)*inv;w+=DT*3.5*(gx*cy-gy*cx)*inv
        np.clip(h[:,:,:,:3],-95,95,out=h[:,:,:,:3])
        prev=h
        adv=transport(prev,prev,DT*SCALE)
        # MacCormack reverses the first transport and estimates its interpolation
        # error on the original grid. Limit the corrected scalars to local bounds.
        back=transport(adv[:,:,:,3:],prev,-DT*SCALE)
        delta=.5*(prev[:,:,:,3:]-back)
        h=adv
        lo=minimum_filter(prev[:,:,:,3:],size=(3,3,3,1));hi=maximum_filter(prev[:,:,:,3:],size=(3,3,3,1))
        h[:,:,:,3:]=np.clip(adv[:,:,:,3:]+delta,lo,hi)
        v,u,w,f,heat=np.moveaxis(h,3,0)
        # Use matching backward divergence and forward pressure differences.
        # The resulting Laplacian matches the discrete Neumann eigenvalues.
        div=(v-np.roll(v,1,0))+(u-np.roll(u,1,1))+(w-np.roll(w,1,2))
        div[0]+=v[-1];div[:,0]+=u[:,-1];div[:,:,0]+=w[:,:,-1]
        spectrum=dctn(div,type=2,norm='ortho',workers=4);spectrum/=lamb;spectrum[0,0,0]=0
        p=idctn(spectrum,type=2,norm='ortho',workers=4)
        v[:-1]-=p[1:]-p[:-1];u[:,:-1]-=p[:,1:]-p[:,:-1];w[:,:,:-1]-=p[:,:,1:]-p[:,:,:-1]
        v[:2]=np.maximum(v[:2],0)
        f[:]=np.maximum(0,f-DT*.58)
        heat[:]=np.maximum(0,heat*(1-.96*DT)+DT*.55*f)
        if step%2!=1 or step//2<60:continue
        # Self-absorbed emission integrated along the camera ray. Air/fuel
        # interfaces carry hotter sheets than the partially mixed interior.
        fy,fx,fz=np.gradient(f);front=np.minimum(1,6.1*SCALE*np.sqrt(fx*fx+fy*fy+fz*fz))
        emiss=np.clip(f,0,1)**.92*(.014+1.22*front)*np.minimum(1,heat*2.6)
        emiss*=np.clip((1.06-f)*1.85,.15,1)
        depth=np.cumsum(f[:,:,::-1]*(.12/SCALE),axis=2)[:,:,::-1]
        vis=emiss*np.exp(-depth)
        energy=1-np.exp(-np.sum(vis,axis=2)*(.43/SCALE))
        temp=np.sum(vis*np.clip(heat*1.18,0,1),axis=2)/(np.sum(vis,axis=2)+.00001)
        # Taper the open upper boundary before resampling into renderer space.
        energy*=np.clip((NY-1-y[:,:,0]*SCALE)/10,0,1)
        native=np.stack((energy,temp),axis=2)[::-1]
        scaled=cv2.resize(native,(133,156),interpolation=cv2.INTER_CUBIC)
        target=np.zeros((176,144,2),'f');target[12:168,6:139]=scaled
        frames.append(target)
    out=frames[24:]
    for i in range(24):
        t=(i+1)/24;t=t*t*(3-2*t);out[-24+i]=(1-t)*out[-24+i]+t*frames[i]
    return [np.uint8(np.clip(f,0,1)*255+.5) for f in out]
if __name__=='__main__':
    encode(run(),Path(__file__).with_name('hearth_field.inl'))
