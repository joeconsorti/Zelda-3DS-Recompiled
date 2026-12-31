// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import java.io.*;
import java.nio.file.*;
import java.util.Locale;

// Keep the game's private directory private. Only slot files and the
// separate textures directory are reachable from the launcher.
final class FolderStore {
    static final boolean MM=true;
    static final String[] SLOTS=MM?new String[]{"save0.bin","save1.bin","save2.bin"}:
        new String[]{"save00.bin","save01.bin","save02.bin","save03.bin","save04.bin","save05.bin","system.dat"};
    final File root;
    final boolean textures;

    FolderStore(File files,boolean textures) throws IOException {
        this.textures=textures;
        root=textures?new File(files,"textures"):files;
        if(!root.isDirectory()&&!root.mkdirs())throw new IOException("Folder unavailable");
        if(!root.getCanonicalFile().equals(new File(files.getCanonicalFile(),textures?"textures":"")))
            throw new IOException("Invalid folder");
    }
    File resolve(String name)throws IOException {
        if(name==null || name.isEmpty() || name.startsWith(".") || name.length()>200 || name.contains("/") ||
            name.contains("\\") || name.matches(".*[\\p{Cntrl}].*"))throw new IOException("Invalid filename");
        if(textures){
            if(!name.toLowerCase(Locale.ROOT).matches(".+\\.(png|webp|ktx|ktx2|dds|jpg|jpeg|zip|json|zmod|zmod\\.off)"))
                throw new IOException("Choose a .zmod pack or texture file");
        }else if(!java.util.Arrays.asList(SLOTS).contains(name))throw new IOException("Unknown slot");
        File f=new File(root,name);
        if(Files.isSymbolicLink(f.toPath()) || !f.getCanonicalFile().getParentFile().equals(root.getCanonicalFile()))
            throw new IOException("Invalid path");
        return f;
    }
    static boolean valid(byte[] data,boolean mm){
        if(data.length!=(mm?0x13618:5340))return false;
        if(mm && (data[0]!='M'||data[1]!='J'||data[2]!='R'||data[3]!=8))return false;
        int pos=mm?0x1a88:data.length-4;
        if(!mm && (data[pos+2]!=0||data[pos+3]!=0))return false;
        int crc=mm?0x1017:0;
        for(int i=0;i<data.length;i++){
            if(i!=pos && i!=pos+1)crc^=data[i]&255;
            for(int j=0;j<8;j++)crc=(crc>>>1)^((crc&1)!=0?0xa001:0);
        }
        return crc==((data[pos]&255)|((data[pos+1]&255)<<8));
    }
    static void copy(InputStream in,OutputStream out,long limit)throws IOException{
        if(in==null||out==null)throw new IOException("Document unavailable");
        byte[] b=new byte[65536];
        long count=0;
        for(int n;(n=in.read(b))!=-1;){
            if(n==0 || (count+=n)>limit)throw new IOException("Invalid or oversized file");
            out.write(b,0,n);
        }
        if(count==0)throw new IOException("Empty file");
    }
    static void replace(File from,File to)throws IOException{
        Files.move(from.toPath(),to.toPath(),StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
    }
    static void backup(File source,File dest)throws IOException{
        File tmp=File.createTempFile(".copy",null,dest.getParentFile());
        try{
            try(FileInputStream in=new FileInputStream(source);FileOutputStream out=new FileOutputStream(tmp)){
                copy(in,out,1048576);out.getFD().sync();
            }
            replace(tmp,dest);
        }finally{tmp.delete();}
    }
    File previous(String name)throws IOException{
        return new File(root,".before-import-"+resolve(name).getName());
    }
    void put(String name,InputStream in)throws IOException{
        File dst=resolve(name);
        File tmp=File.createTempFile(".import",null,root);
        try{
            try(FileOutputStream out=new FileOutputStream(tmp)){
                copy(in,out,textures?2147483648L:0x13618);out.getFD().sync();
            }
            if(textures && name.toLowerCase(Locale.ROOT).matches(".*\\.zmod(\\.off)?")){
                if(!name.endsWith(".zmod") && !name.endsWith(".zmod.off"))
                    throw new IOException("Use a lowercase .zmod extension");
                try(DataInputStream header=new DataInputStream(new FileInputStream(tmp))){
                    if(header.readLong()!=(MM?0x5a4d4f44314d4d33L:0x5a4d4f44314f4f54L))
                        throw new IOException("Incompatible mod or wrong game");
                    int entries=Integer.reverseBytes(header.readInt());
                    if(entries<1 || entries>32768 || tmp.length()>1073741824L ||
                       Integer.reverseBytes(header.readInt())!=tmp.length())
                        throw new IOException("Invalid or incomplete mod");
                }
            }
            if(!textures){
                if(name.equals("system.dat") || !valid(Files.readAllBytes(tmp.toPath()),MM))
                    throw new IOException("Wrong game, save size or checksum");
                if(dst.isFile())backup(dst,previous(name));
                int index=name.charAt(MM?4:5)-'0';
                // A different player's cycle or recovery snapshot must never
                // supersede the new slot. Preserve the previous cycle for export.
                File cycle=new File(root,".cycle"+index+".v1");
                boolean archiveCycle=MM && cycle.isFile();
                File old=new File(root,".before-import-cycle"+index);
                if(archiveCycle)replace(cycle,old);
                try{
                    replace(tmp,dst);
                }catch(IOException e){
                    if(archiveCycle)replace(old,cycle);
                    throw e;
                }
                try{
                    File recent=new File(root,".recover"+index+".0");
                    Files.deleteIfExists(new File(root,".recover"+index+".1").toPath());
                    Files.deleteIfExists(recent.toPath());
                    backup(dst,recent);
                }catch(IOException e){
                    throw new IOException("Save imported but recovery copy unavailable",e);
                }
            }else replace(tmp,dst);
        }finally{tmp.delete();}
    }
}
