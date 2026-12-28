"""Read a local ACG item model, including the original compressed models."""
import struct


def expand(src):
    if len(src)<20 or src[:5]!=b'AT5PX' or int.from_bytes(src[5:7],'little') != len(src):
        raise ValueError('Invalid AT5PX item')
    codes=src[7:16]
    size=int.from_bytes(src[16:20],'little')
    if not 16384<=size<=1048576 or len(set(codes))!=9:
        raise ValueError('Invalid item size or flags')
    out=bytearray()
    it=iter(src[20:])
    for flags in it:
        for bit in range(7,-1,-1):
            if len(out)>=size:
                break
            val=next(it)
            if flags & (1<<bit):
                out.append(val)
            elif val>>4 in codes:
                code=codes.index(val>>4)
                other=(val&15) + (code==1) - (code==5)
                n=[other]*4
                if code:
                    n[(code-1)%4]+=1 if code>4 else -1
                out.extend(((n[0]<<4)|n[1], (n[2]<<4)|n[3]))
            else:
                offset=4096-((val&15)*256+next(it))
                if offset>len(out):
                    raise ValueError('Bad item backreference')
                for j in range((val>>4)+3):
                    out.append(out[-offset])
        if len(out)>=size:
            break
    if len(out)!=size or next(it,None)!=None or out[:4]!=b'SIR0':
        raise ValueError('Truncated or overlong item')
    return bytes(out)


def model(name):
    from data import rom
    from extra import parse_model
    path=('item/'+name.replace('予備','β備')+'.b3d').encode('cp932').decode('latin1')
    return parse_model(expand(bytes(rom.getFileByName(path))))


def popup(name):
    """Project the coloured faces in the ACG pop-up mesh, never infer letters."""
    import numpy as np
    from PIL import Image, ImageDraw
    from supplement import inspection_data
    # Same pose and handedness as itemBasis() in src/model.h.
    q = np.asarray(inspection_data()[1]["^"+name], dtype=float)
    x,y,z,w = q / np.linalg.norm(q)
    view = np.array([
        [1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
        [-2*(x*y+z*w), 2*(x*x+z*z)-1, -2*(y*z-x*w)],
        [-2*(x*z-y*w), -2*(y*z+x*w), 2*(x*x+y*y)-1],
    ])
    tex, mesh, faces=model(name)
    polygons=[]
    p=0
    for _ in range(faces):
        count=struct.unpack_from('<h',mesh,p)[0]
        verts=np.frombuffer(mesh,'<i2',count*8,p+2).reshape(count,8)
        p+=2+count*16
        u,v=verts[:,6:].mean(axis=0).astype(int)
        if u>=16 or v>=16:
            continue
        color=struct.unpack_from('<H',tex,2*(v*128+u))[0]
        rgb=np.array([color>>11,(color>>5)&63,color&31])*[8,4,8]
        screen = verts[:,:3] @ view.T
        polygons.append((screen[:,2].mean(),screen[:,:2],rgb))
    assert p==len(mesh) and len(polygons)>12
    xy=np.vstack([p[1] for p in polygons])
    origin=xy.min(axis=0)
    scale=(np.array([301,191]) / (xy.max(axis=0)-origin))
    out=Image.new("RGBA",(384,384))
    d=ImageDraw.Draw(out)
    for _,pts,rgb in sorted(polygons,key=lambda p:p[0]):
        points=(pts-origin)*scale+[42,44]
        if name == "飛び出す絵本３":
            # The DS inventory tile spaces the four silhouettes apart.
            # Keep the purple strip visible between blue and green after
            # downsampling, without changing any faces in the 3D viewer.
            r,g,b = rgb
            if b == 0 and r:
                points += [0, 26]
            elif b == 0:
                points += [8, -5]
            elif g > r:
                points += [-30, -38]
            else:
                points += [-20, -30]
        d.polygon([tuple(v) for v in points],tuple(np.minimum(rgb*1.28,255).astype(int)))
    return out
