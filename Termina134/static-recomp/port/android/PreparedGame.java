// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import java.io.*;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

final class PreparedGame {
    // Change the stamp when the native compiler or either archive format changes.
    static final String STAMP = "ready-us1-e1ecb433-mm10-v1";
    final File live, stage, old;
    PreparedGame(File root) {
        live = new File(root,"mm3d");
        stage = new File(root,"mm3d.preparing");
        old = new File(root,"mm3d.previous");
    }
    // This marker describes a compatible archive pair, never a playable program.
    static final String UPDATING = "updating-us1-mm10-v1";
    private static final String[] SOURCES = {
        UPDATING, "ready-us1-c95570d6-mm10-v1", "ready-us1-2634324d-mm10-v1", "ready-us1-2683c59a-mm10-v1", "ready-us1-ff5195ae-mm10-v1", "ready-us1-7a288294-mm10-v1", "ready-us1-e24091a1-mm10-v1", "ready-us1-55fa305e-mm10-v1", "ready-us1-8a85f68f-mm10-v1",
        "ready-us1-a26e20fc-mm10-v1", "ready-us1-6fac054a-mm10-v1"
    };
    private static boolean sized(File dir,String key,long length){
        File file=new File(dir,key);
        return file.isFile() && file.length()==length;
    }
    private static boolean archives(File dir){
        return sized(dir,"pack",1784566064L) && sized(dir,"scene.bin",610496264L);
    }
    private static boolean program(File dir){
        return sized(dir,"arm64.bin",30238780) && sized(dir,"entries.bin",5396932)
            && sized(dir,"initial.bin",5967872) && sized(dir,"thumb.txt",137056);
    }
    private static boolean complete(File dir){return archives(dir) && program(dir);}
    private File upgradeSource(){
        if(new File(live,STAMP).exists())return null;
        for(String name:SOURCES)
            if(sized(live,name,1) && sized(live,"initial.bin",5967872) && archives(live))
                return new File(live,name);
        return null;
    }
    boolean canUpgrade(){return upgradeSource()!=null;}
    void stageUpgrade() throws IOException {
        if(!canUpgrade())throw new IOException("Select the game file to prepare this version.");
        // The importer verifies the original image and only regenerates code.
        // Both archives stay in place, even when hard links are unavailable.
        Files.copy(new File(live,"initial.bin").toPath(),new File(stage,"previous.bin").toPath());
    }
    private static void replace(File src,File dst)throws IOException{
        Files.move(src.toPath(),dst.toPath(),StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
    }
    void publishUpgrade()throws IOException{
        File source=upgradeSource();
        if(source==null || !program(stage) || new File(stage,"previous.bin").exists()
                || new File(stage,"source.cci").exists())
            throw new IOException("Incomplete game code update");
        // Rename the old stamp first. If interrupted between replacements,
        // the next launch recompiles from the untouched original image.
        // No mixed set of files can be marked ready for either revision.
        File pending=new File(live,UPDATING);
        if(!source.equals(pending))replace(source,pending);
        for(String name:new String[]{"entries.bin","thumb.txt","arm64.bin"})
            replace(new File(stage,name),new File(live,name));
        if(!complete(live))throw new IOException("Incomplete game code update");
        replace(pending,new File(live,STAMP));
    }
    boolean ready() {
        return sized(live,STAMP,1) && !new File(live,UPDATING).exists() && complete(live);
    }
    void recover() throws IOException {
        if (!live.exists() && old.exists()) Files.move(old.toPath(),live.toPath());
    }
    private static void remove(File file) throws IOException {
        if (!Files.isSymbolicLink(file.toPath())) {
            File[] children=file.listFiles();
            if(children!=null)for(File child:children)remove(child);
        }
        Files.deleteIfExists(file.toPath());
    }
    void reset() throws IOException {
        recover();
        remove(stage);
        Files.createDirectory(stage.toPath());
    }
    void discard() throws IOException {remove(stage);}
    void publish() throws IOException {
        if(!complete(stage)||new File(stage,"previous.bin").exists()||new File(stage,"source.cci").exists())
            throw new IOException("Incomplete game preparation");
        try(FileOutputStream stamp=new FileOutputStream(new File(stage,STAMP))){
            stamp.write(1);
            stamp.getFD().sync();
        }
        remove(old);
        if(live.exists())Files.move(live.toPath(),old.toPath());
        try {Files.move(stage.toPath(),live.toPath());}
        catch(IOException failure){recover();throw failure;}
        try {remove(old);} catch(IOException ignored) {} // next publication retries
    }
}
