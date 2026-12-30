// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.recomp;

import java.io.*;
import java.security.MessageDigest;
import java.util.Arrays;

final class Cartridge {
    static final int IMAGE=4567040, TEXT=3971496;
    static final String IMAGE_SHA="ef210566e1d9d16879a746dfb063fcbad232f0171d860de906531ecc526cc020";
    static final String MODULE_SHA="cb72e08ccd81d7c0164f5a06312556f9e5e48a0d0c84ad1f26b2150b9ebadddb";
    final byte[] image;
    final long start,length;

    static void check(boolean ok) throws IOException {
        if (!ok) throw new IOException("Invalid or unsupported game. Select a decrypted US Rev 1 CCI.");
    }
    static int u32(byte[] a,int i) {
        return (a[i]&255)|((a[i+1]&255)<<8)|((a[i+2]&255)<<16)|(a[i+3]<<24);
    }
    static long u(byte[] a,int i){return u32(a,i)&0xffffffffL;}
    static byte[] read(RandomAccessFile f,long p,int n)throws IOException {
        check(p>=0&&n>0&&p<=f.length()-n);
        byte[] a=new byte[n];f.seek(p);f.readFully(a);return a;
    }
    static byte[] expand(byte[] a)throws IOException {
        int n=a.length;
        check(n>=8&&n<=IMAGE);
        int tail=u32(a,n-8), stop=n-(tail&0xffffff),pos=n-(tail>>>24),out=IMAGE;
        check((tail>>>24)>=8&&stop>=0&&pos>=stop&&u(a,n-4)==IMAGE-n);
        byte[] data=Arrays.copyOf(a,IMAGE);
        while(pos>stop) {
            int flags=data[--pos];
            for(int mask=128;mask>0&&pos>stop;mask>>=1) {
                if((flags&mask)==0) {
                    check(out>=pos);data[--out]=data[--pos];
                }else{
                    check(pos>=stop+2);
                    pos-=2;
                    int pair=(data[pos]&255)|((data[pos+1]&255)<<8);
                    int count=3+(pair>>>12),offset=3+(pair&4095);
                    check(out-count>=pos&&out+offset<=IMAGE);
                    while(count-->0){--out;data[out]=data[out+offset];}
                }
            }
        }
        check(out==stop);return data;
    }
    static byte[] hash(byte[] a)throws Exception{return MessageDigest.getInstance("SHA-256").digest(a);}
    static boolean matches(byte[] a,String hex)throws Exception {
        byte[] digest=hash(a);
        for(int i=0;i<32;i++) if((digest[i]&255)!=Integer.parseInt(hex.substring(i*2,i*2+2),16))return false;
        return true;
    }
    Cartridge(File file)throws Exception {
        try(RandomAccessFile f=new RandomAccessFile(file,"r")) {
            byte[] card=read(f,0,512);
            check(u32(card,256)==0x4453434e);
            long base=u(card,288)*512,extent=u(card,292)*512;
            check(base>=512&&base+extent<=f.length()&&extent>=2560);
            byte[] h=read(f,base,2560);
            check(u32(h,256)==0x4843434e&&(h[399]&4)!=0&&h[398]==0&&u(h,384)==1024);
            check(u(h,280)==0x33500&&u(h,284)==0x40000&&u(h,528)==0x100000&&u(h,536)==TEXT);
            check(Arrays.equals(hash(Arrays.copyOfRange(h,512,1536)),Arrays.copyOfRange(h,352,384)));
            long ex=u(h,416)*512,exSize=u(h,420)*512;
            check(ex>=2560&&exSize>=512&&ex+exSize<=extent);
            byte[] files=read(f,base+ex,512);
            int entry=-1;
            for(int j=0;j<10;j++) {
                if(u32(files,16*j)==0x646f632e&&u32(files,16*j+4)==101){check(entry<0);entry=j;}
            }
            check(entry>=0);
            long offset=512+u(files,16*entry+8),size=u(files,16*entry+12);
            check(size<=IMAGE&&offset+size<=exSize);
            byte[] data=read(f,base+ex+offset,(int)size);
            check(Arrays.equals(hash(data),Arrays.copyOfRange(files,480-32*entry,512-32*entry)));
            image=(h[525]&1)!=0?expand(data):data;
            check(image.length==IMAGE&&matches(image,IMAGE_SHA));
            long rom=u(h,432)*512,romSize=u(h,436)*512;
            check(rom>=ex+exSize&&rom+romSize<=extent);
            byte[] iv=read(f,base+rom,96);
            int power=u32(iv,76);
            check(u32(iv,0)==0x43465649&&u(iv,4)==65536&&power>=9&&power<=20&&u(iv,84)==92);
            long block=1L<<power,delta=(96+u(iv,8)+block-1)&-block;
            start=base+rom+delta;length=u(iv,68);
            check(u(iv,72)==0&&length>=40&&delta+length<=romSize);
            byte[] level=read(f,start,40);
            check(u(level,0)==40&&u(level,36)<=length);
        }
    }
    interface Compiler { byte[] compile(byte[] image); }
    byte[] prepare(File dir,Compiler compiler)throws Exception {
        File saved=new File(dir,MODULE_SHA+".a64");
        if(saved.isFile()&&saved.length()==TEXT+6241504) {
            try(RandomAccessFile f=new RandomAccessFile(saved,"r")) {
                byte[] code=read(f,0,(int)f.length());
                if(matches(code,MODULE_SHA))return code;
            }
        }
        byte[] code=compiler.compile(image);
        if(code==null||code.length!=TEXT+6241504||!matches(code,MODULE_SHA))
            throw new IOException("Native compiler output failed verification");
        File tmp=File.createTempFile("saria",".tmp",dir);
        try {
            try(FileOutputStream out=new FileOutputStream(tmp)) {out.write(code);out.getFD().sync();}
            if(!tmp.renameTo(saved))throw new IOException("Could not install compiled module");
        }finally{tmp.delete();}
        return code;
    }
}
