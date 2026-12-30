// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;
import java.io.*;
import java.nio.file.*;
import java.util.Arrays;
public final class Folders {
    interface Attempt {void run()throws IOException;}
    static void denied(Attempt op)throws IOException{
        try{op.run();throw new AssertionError("unexpected access");}catch(IOException expected){}
    }
    public static void main(String[] args)throws Exception{
        File temp=Files.createTempDirectory("folder-check").toFile();
        FolderStore saves=new FolderStore(temp,false), textures=new FolderStore(temp,true);
        byte[] data=Files.readAllBytes(Paths.get(args[0]));
        assert FolderStore.valid(data,FolderStore.MM);
        String name=FolderStore.SLOTS[0];
        Path dst=saves.resolve(name).toPath();
        Files.write(dst,new byte[]{1,2,3});
        Files.write(temp.toPath().resolve(".recover0.0"),new byte[]{4});
        Files.write(temp.toPath().resolve(".recover0.1"),new byte[]{5});
        if(FolderStore.MM)Files.write(temp.toPath().resolve(".cycle0.v1"),new byte[]{6});
        saves.put(name,new ByteArrayInputStream(data));
        assert Arrays.equals(data,Files.readAllBytes(dst));
        assert Arrays.equals(data,Files.readAllBytes(temp.toPath().resolve(".recover0.0")));
        assert Arrays.equals(Files.readAllBytes(saves.previous(name).toPath()),new byte[]{1,2,3});
        assert !Files.exists(temp.toPath().resolve(".recover0.1"));
        assert !Files.exists(temp.toPath().resolve(".cycle0.v1"));
        byte[] bad=data.clone();bad[30]^=1;
        denied(()->saves.put(name,new ByteArrayInputStream(bad)));
        denied(()->saves.put(name,new ByteArrayInputStream(new byte[0])));
        assert Arrays.equals(data,Files.readAllBytes(dst));
        denied(()->saves.resolve("foo"));
        denied(()->textures.resolve("../save0.bin"));
        denied(()->textures.resolve("/private.png"));
        denied(()->textures.resolve(".fake.zip"));
        denied(()->textures.resolve("fake.apk"));
        denied(()->textures.resolve("bad\\name.png"));
        textures.put("Example.zip",new ByteArrayInputStream(data));
        ByteArrayOutputStream copy=new ByteArrayOutputStream();
        try(InputStream in=new FileInputStream(textures.resolve("Example.zip"))){FolderStore.copy(in,copy,Long.MAX_VALUE);}
        assert Arrays.equals(copy.toByteArray(),data);
        assert !textures.root.equals(temp);
        System.out.println("PASS "+name+" CRC, invalid import, backups, traversal, texture round trip");
    }
}
