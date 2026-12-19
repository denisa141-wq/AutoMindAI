#!/usr/bin/env python3
"""Compose independently framed skull and MHR-126 renders into one review image."""
from __future__ import annotations
import argparse
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--skull",type=Path,required=True)
    p.add_argument("--mhr",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    a=p.parse_args()
    for path in (a.skull,a.mhr):
        if not path.is_file(): raise FileNotFoundError(path)
    skull=Image.open(a.skull).convert("RGB")
    mhr=Image.open(a.mhr).convert("RGB")
    panel_w=1100; panel_h=1100; header_h=110; footer_h=90; gap=28
    def fit(img):
        img.thumbnail((panel_w,panel_h),Image.Resampling.LANCZOS)
        canvas=Image.new("RGB",(panel_w,panel_h),(38,42,49))
        canvas.paste(img,((panel_w-img.width)//2,(panel_h-img.height)//2))
        return canvas
    left,right=fit(skull),fit(mhr)
    out=Image.new("RGB",(panel_w*2+gap,header_h+panel_h+footer_h),(25,29,35))
    draw=ImageDraw.Draw(out)
    try:
        font=ImageFont.truetype("DejaVuSans.ttf",34)
        small=ImageFont.truetype("DejaVuSans.ttf",22)
    except OSError:
        font=small=ImageFont.load_default()
    draw.text((40,28),"AUTOMINDAI — 3D PROTOTYPE",font=font,fill=(238,242,247))
    y=header_h
    out.paste(left,(0,y)); out.paste(right,(panel_w+gap,y))
    draw.text((32,y+18),"SKULL SOURCE · ORIGINAL STL FRAME",font=small,fill=(240,240,240))
    draw.text((panel_w+gap+32,y+18),"METAHUMAN · NATIVE MHR-126 FRAME",font=small,fill=(240,240,240))
    draw.text((40,y+panel_h+25),"Separate views: source coordinate systems are not yet anatomically registered.",font=small,fill=(225,190,120))
    draw.text((40,y+panel_h+55),"126 bone guides shown for reference; skull and rig transforms/weights remain unchanged.",font=small,fill=(190,200,210))
    a.output.parent.mkdir(parents=True,exist_ok=True)
    out.save(a.output,format="PNG",optimize=True)
    print("COMPOSITE_RENDER_PASS",a.output,a.output.stat().st_size)
if __name__=="__main__": main()
