"""Map the player's ACG texture islands onto the locally restored icon art."""
from functools import lru_cache
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from legacy_pack import LZ, master, local
from ds_item import model, popup

# Exclusive upper bounds. Related states reuse one material, never one inscription.
INDIVIDUAL = {6,8,30,50,51,52,57,69,70,71,124,138,*range(84,91)}
SYMBOL = {5,7,10,11,12,13,15,28,49,72,73,74,75,76,99,100,102,115,116,140,
          *range(105,114)}
# For these tiny silhouettes no edition of the reference layer has a
# one-to-one 2D projection. Restrict the generated layer to surface shading.
LOCKED = {0,2,14,17,35,36,37,38,39,40,41,42,44,45,46,47,53,58,59,61,62,
          63,64,65,79,80,81,82,83,91,92,94,95,96,97,98,103,104,119,120,
          121,122,123,126,127,128,134,135,136,137}
CUTS = {
    "MENU":(24,35,606,216), "MAP":(713,34,1190,220),
    "ITEM":(14,285,580,450), "FILE":(14,533,584,705),
    "LEFT":(92,731,279,1204), "RIGHT":(947,731,1147,1204),
    "BACK":(363,896,849,1085),
}


def hud(key,raw):
    base = key.removesuffix("_OFF")
    sprite = master("hud").crop(CUTS[base])
    a = sprite.getchannel("A")
    bounds = a.point(lambda v:255 if v>156 else 0).getbbox()
    x,y,r,b = raw.getchannel("A").getbbox()
    pic = sprite.crop(bounds).resize(((r-x)*3,(b-y)*3), LZ)
    rgba = np.array(pic)
    rgba[rgba[:,:,3]<64] = 0
    if key.endswith("_OFF"):
        # Same shape as the active button. Leave the silver edge active.
        sl = slice(0,round(pic.width*.8)) if base=="ITEM" else slice(round(pic.width*.2),None)
        body=rgba[:,sl,:3]
        body[:]=np.minimum(body,110)
    out=Image.new("RGBA",(raw.width*3,raw.height*3))
    out.paste(Image.fromarray(rgba),(3*x,3*y))
    return out


def project(dst, src, origin, right, bottom):
    # Transform an unmirrored DS UV island. All inputs are in 384x384 space.
    a=np.array(origin)
    axes=np.column_stack([np.array(right)-a,np.array(bottom)-a])
    assert np.linalg.det(axes)>0
    inv=np.diag(src.size) @ np.linalg.inv(axes)
    mat=np.column_stack([inv,-inv@a])
    layer=src.convert("RGBA").transform(dst.size,Image.Transform.AFFINE,
            tuple(mat.ravel()),Image.Resampling.BICUBIC)
    dst.alpha_composite(layer)


def print_mask(tex, slot):
    if slot in (6,8):
        rgb=np.asarray(tex.crop((5,6,124,55)),dtype=int)
        a=np.clip((abs(rgb[:,:,0]-rgb[:,:,2])-12)*1.73,0,255)
        ink=Image.new("RGBA",a.shape[::-1],"#0756d3" if slot==6 else "#dc2318")
    elif slot==138:
        rgb=np.asarray(tex.crop((9,21,115,40)),dtype=int)
        red=rgb[:,:,0]-rgb[:,:,1]>38
        a=np.clip((139-rgb[:,:,1])*5,0,255)
        a[red]=np.maximum(a[red],205)
        ink=Image.fromarray(np.where(red[:,:,None], [192,14,16], [18,14,15]).astype("u1")).convert("RGBA")
    else:
        uv,thr={30:((10,39,119,66),160),57:((35,9,96,65),145),
                124:((4,14,97,54),173)}[slot]
        part=tex.crop(uv).convert("L")
        a=np.clip((thr-np.asarray(part,dtype=int))*5,0,255)
        if slot==30:
            # The folds on this crumpled note can be as dark as the ink.
            # Keep only the five printed islands and their pen strokes.
            yy,xx=np.indices(a.shape)
            ink_area=np.zeros_like(a,dtype=bool)
            for x0,y0,x1,y1 in ((3,5,23,27),(29,10,39,21),(45,4,67,25),
                                (70,10,87,21),(91,4,104,24)):
                ink_area|=(xx>=x0)&(xx<x1)&(yy>=y0)&(yy<y1)
            a[~ink_area]=0
        ink=Image.new("RGBA",part.size,"#1e1818")
    ink.putalpha(Image.fromarray(a.astype("u1")))
    return ink


def individual(i,name,tex):
    k=50 if 50<=i<=52 else 84 if 84<=i<=90 else i
    dst=master("single-"+str(k)).resize((384,384),LZ).convert("RGBA")
    if i in (69,70,71):
        obj=popup(name)
        # The card stands are separate from the coloured faces. Keep them
        # behind the cutouts so the floating letters still read as pop-ups.
        d=ImageDraw.Draw(dst)
        for x,y,foot in {
            69:((88,174,209),(167,154,212),(246,196,256),(278,99,232)),
            70:((118,130,216),(222,137,203),(321,149,235),(245,215,254)),
            71:((88,159,207),(173,150,249),(255,165,242),(306,172,254)),
        }[i]:
            d.line((x,y,x,foot),fill="#624934",width=10)
            d.line((x-2,y,x-2,foot),fill="#e0c49b",width=5)
        shadow=Image.new("RGBA",obj.size,"#211921")
        shadow.putalpha(obj.getchannel("A").filter(ImageFilter.MaxFilter(11)))
        dst.alpha_composite(shadow)
        dst.alpha_composite(obj)
    elif i in (50,51,52):
        dial=tex.crop((1,1,68,68)).convert("RGBA")
        a=Image.new("L",dial.size)
        ImageDraw.Draw(a).ellipse((2,2,64,64),fill=255)
        dial.putalpha(a)
        dial=dial.resize((234,234),LZ).rotate(-34,Image.Resampling.BICUBIC)
        dst.alpha_composite(dial,(68,92))
    elif 84<=i<=90:
        # Preserve actual spade pips. Do not re-infer a number from the dots.
        crop=tex.crop((76,27,114,99)).convert("L")
        mask=crop.point(lambda v:max(0,min(255,(159-v)*4)))
        pips=Image.new("RGBA",crop.size,"#201b20")
        pips.putalpha(mask)
        project(dst,pips,(201,47),(315,139),(66,227))
    else:
        corners={
            6:((58,255),(248,74),(133,325)), 8:((55,250),(256,73),(118,324)),
            30:((68,263),(273,91),(113,315)), 57:((76,197),(208,91),(178,311)),
            124:((65,208),(243,59),(141,299)),138:((66,253),(278,82),(102,303))
        }
        project(dst,print_mask(tex,i),*corners[i])
    return dst


def marked(i,tex,dst):
    if i in (5,7):
        # Card faces, including the printed number, come from that colour's own set.
        card=tex.crop((1,1,76,48)).transpose(Image.Transpose.ROTATE_90)
        if i==5:
            # This face of the blue key card uses a mirrored U in the model.
            card=card.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
        project(dst,card,(173,94),(341,94),(98,323))
    elif i in (11,12,13):
        quad=tex.crop((0,0,64,64))
        project(dst,quad,(191,25),(361,193),(23,193))
    elif i in (28,73,115,116):
        project(dst,tex.crop((5,2,104,61)),(17,222),(234,24),(146,355))
    elif i in (15,49,140):
        face=tex.crop((26,11,97,84)).convert("RGBA")
        mask=Image.new("L",face.size)
        ImageDraw.Draw(mask).ellipse((1,0,70,72),fill=255)
        face.putalpha(mask)
        dst.alpha_composite(face.resize((154,154),LZ).rotate(45,Image.Resampling.BICUBIC),(184,34))
    elif i==10:
        dst.alpha_composite(tex.crop((1,1,54,55)).resize((144,145),LZ).convert("RGBA"),(195,38))
    elif 72<=i<=76:
        badge=tex.crop((0,0,64,82)).convert("RGBA")
        mask=Image.new("L",badge.size)
        ImageDraw.Draw(mask).polygon([(1,0),(62,0),(62,42),(55,63),(32,81),(7,63),(1,42)],fill=255)
        badge.putalpha(mask)
        dst=Image.new("RGBA",dst.size,"#737373")
        project(dst,badge,(37,112),(251,22),(140,364))
    elif i in (99,100,102):
        panel=tex.crop((0,0,127,124)).resize((303,303),LZ).convert("RGBA")
        mask=Image.new("L",panel.size)
        ImageDraw.Draw(mask).ellipse((1,1,301,301),fill=255)
        panel.putalpha(mask)
        dst.alpha_composite(panel,(40,39))
    elif 105<=i<=113:
        # Keep the ID portrait from the actual card, not an AI reinterpretation.
        dst.alpha_composite(tex.crop((0,0,110,69)).resize((241,207),LZ).convert("RGBA"), (72,67))
    return dst


@lru_cache(None)
def sheet(idx):
    return master(f"items-{idx}").resize((1200,1200),LZ)


def icon(i,name,unique,sharp):
    from legacy_art import rgb565
    def texture():
        return rgb565(np.frombuffer(model(name)[0],"<u2").reshape(128,128))
    if i in INDIVIDUAL:
        dst=individual(i,name,texture())
        method="ImageGen 独立底图 + ACG " + ("模型投影" if i in (69,70,71) else "原贴图线索")
    else:
        x,y=(unique%6)*200,(unique%36//6)*200
        dst=sheet(unique//36).crop((x+31,y+31,x+169,y+169)).resize((384,384),LZ)
        method="ImageGen · 图集"
        if i in SYMBOL:
            dst=marked(i,texture(),dst)
            method+=" + ACG 原标记"
        elif i in LOCKED:
            # Protect every edge and coloured region, allowing the new
            # shading only where both versions agree on the local material.
            original=sharp.crop((3,3,69,69)).resize((384,384),LZ)
            diff=np.asarray(dst,dtype=float)-np.asarray(original)
            agree=np.max(abs(diff[:,:,:3]),axis=2)<58
            dst=Image.composite(dst,original,Image.fromarray(agree))
            method+=" + 原形状/色彩约束"
    # Apply a shared frame and alpha from the original DS tile to all states.
    if i in INDIVIDUAL:
        dst.save(local/"legacy"/"hud"/"detail"/f"icon-{i:03d}.png")
    out=sharp.copy()
    framed=Image.new("RGB",dst.size,"#737373")
    framed.paste(dst,(0,0),dst.getchannel("A"))
    out.paste(framed.resize((66,66),LZ),(3,3))
    out.putalpha(sharp.getchannel("A"))
    return out,method
