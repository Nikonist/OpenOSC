#!/usr/bin/env python3
# The RLE encoder follows lv_font_conv 1.5.3's lib/font/compress.js; the
# verification decoder follows LVGL's lv_font_fmt_txt.c.
# Copyright (c) 2018 lv_font_conv authors
# Copyright (c) 2025 LVGL Kft
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
"""Repack checked-in 4bpp DMM font pixels as LVGL compressed format, losslessly.
Input is read from an explicitly selected uncompressed Git revision.
"""
import argparse,re,subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
FILES=[f'src/ui/fonts/{face}_{n}.c' for face in ('ibm','segment') for n in (52,64,72,80)] + ['src/ui/fonts/numeric_56.c']+[f'src/ui/fonts/mono_{n}.c' for n in (64,72,80)]

class Writer:
    def __init__(self):self.bits=[]
    def put(self,v,n):self.bits.extend((v>>i)&1 for i in range(n-1,-1,-1))
    def bytes(self):
        while len(self.bits)%8:self.bits.append(0)
        return bytes(sum(self.bits[i+k]<<(7-k) for k in range(8)) for i in range(0,len(self.bits),8))

def encode(pixels,w,h):
    a=[]
    for y in range(h):
        for x in range(w):a.append(pixels[y*w+x] ^ (pixels[(y-1)*w+x] if y else 0))
    o=Writer();i=0
    while i<len(a):
        j=i+1
        while j<len(a) and a[j]==a[i] and j-i<75:j+=1
        same=j-i;v=a[i];i=j;o.put(v,4)
        if same==1:continue
        same-=1
        if same<=10:
            o.put(v,4)
            for k in range(same):o.put(int(k<same-1),1)
        else:
            same-=11;o.put(v,4)
            for _ in range(11):o.put(1,1)
            o.put(same,6)
    return o.bytes()

def decode(data,w,h):
    # Independent transcription of LVGL's compressed-font decoder.
    bits=''.join(f'{b:08b}' for b in data)+('0'*16);pos=0;prev=0;count=0;state=0;out=[]
    def take(n):
        nonlocal pos
        if pos+n>len(bits):raise ValueError('truncated compressed glyph')
        v=int(bits[pos:pos+n],2);pos+=n;return v
    while len(out)<w*h:
        if state==0:
            v=take(4)
            if pos!=4 and v==prev:count=0;state=1
            prev=v
        elif state==1:
            bit=take(1);count+=1
            if bit:
                v=prev
                if count==11:
                    count=take(6)
                    if count:state=2
                    else:v=take(4);prev=v;state=0
            else:v=take(4);prev=v;state=0
        else:
            v=prev;count-=1
            if count==0:v=take(4);prev=v;state=0
        out.append(v)
    for y in range(1,h):
        for x in range(w):out[y*w+x]^=out[(y-1)*w+x]
    return out

def source(ref,path):return subprocess.check_output(['git','show',ref+':'+path],cwd=ROOT,text=True)

def convert(ref,path,write):
    s=source(ref,path);
    if not re.search(r'(\.bitmap_format\s*=\s*)0',s):raise ValueError(f'{path} is not an uncompressed font at {ref}')
    match=re.search(r'(static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap\[\]\s*=\s*\{)(.*?)(\};)',s,re.S);assert match,path
    raw=bytes(int(n,16) for n in re.findall(r'0x([0-9a-fA-F]+)',re.sub(r'/\*.*?\*/','',match[2],flags=re.S)))
    dsc=re.search(r'(static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc\[\]\s*=\s*\{)(.*?)(\};)',s,re.S);assert dsc,path
    entries=list(re.finditer(r'\.bitmap_index\s*=\s*(\d+).*?\.box_w\s*=\s*(\d+).*?\.box_h\s*=\s*(\d+)',dsc[2]));assert len(entries)==19,(path,len(entries))
    new=bytearray();offsets=[0]; tests=0
    for i in range(1,len(entries)):
        old,w,h=map(int,entries[i].groups()); offsets.append(len(new));pixels=[]
        for k in range(w*h):
            byte=raw[old+k//2];pixels.append((byte>>4) if k%2==0 else (byte&15))
        packed=encode(pixels,w,h);assert decode(packed,w,h)==pixels,(path,i);new.extend(packed);tests+=1
    # LVGL's bit reader may read the following byte at the final boundary.
    new.append(0)
    nums=iter(offsets)
    newdesc=re.sub(r'(\.bitmap_index\s*=\s*)\d+',lambda m:m.group(1)+str(next(nums)),dsc[2]);assert next(nums,None) is None
    lines=['    '+', '.join(f'0x{v:02x}' for v in new[i:i+16])+',' for i in range(0,len(new),16)]
    s=s[:dsc.start(2)]+newdesc+s[dsc.end(2):]
    match=re.search(r'(static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap\[\]\s*=\s*\{)(.*?)(\};)',s,re.S)
    s=s[:match.start(2)]+'\n    /* Lossless LVGL RLE, with XOR row prefilter. */\n'+'\n'.join(lines)+'\n'+s[match.end(2):]
    s,n=re.subn(r'(\.bitmap_format\s*=\s*)0',r'\g<1>1',s,count=1);assert n==1,path
    if write:(ROOT/path).write_text(s)
    return {'file':path,'original_bytes':len(raw),'compressed_bytes':len(new),'verified_glyphs':tests}

def main():
    p=argparse.ArgumentParser();p.add_argument('--source-ref',required=True,help='Git revision containing the uncompressed fonts');p.add_argument('--write',action='store_true');a=p.parse_args();results=[convert(a.source_ref,f,a.write) for f in FILES]
    for r in results:print(r['file'],r['original_bytes'],'->',r['compressed_bytes'])
    print('TOTAL',sum(x['original_bytes'] for x in results),'->',sum(x['compressed_bytes'] for x in results))

if __name__=='__main__':main()
