// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;
import java.nio.file.*;
import java.io.*;

public final class PreparedGameTest {
    static void simulate(File folder) throws IOException{
        String[] files={"initial.bin","arm64.bin","entries.bin","thumb.txt","pack","scene.bin"};
        long[] lengths={5967872,30238780,5396932,137056,1784566064,610496264};
        for(int i=0;i<files.length;i++)
            try(RandomAccessFile out=new RandomAccessFile(new File(folder,files[i]),"rw")){
                out.setLength(lengths[i]);
            }
    }
    static void simulateCompiler(PreparedGame g)throws IOException{
        Path stage=g.stage.toPath();
        Files.move(stage.resolve("previous.bin"),stage.resolve("initial.bin"));
        try(RandomAccessFile arm=new RandomAccessFile(new File(g.stage,"arm64.bin"),"rw");
            RandomAccessFile entries=new RandomAccessFile(new File(g.stage,"entries.bin"),"rw");
            RandomAccessFile thumb=new RandomAccessFile(new File(g.stage,"thumb.txt"),"rw")){
            arm.setLength(30238780);entries.setLength(5396932);thumb.setLength(137056);
        }
    }
    public static void main(String[] args)throws Exception{
        for(boolean surfaceFirst:new boolean[]{true,false}){
            PlaybackState s=new PlaybackState();
            s.ready=surfaceFirst;
            s.resumed=!surfaceFirst;
            assert !s.playing();
            s.ready=s.resumed=true;
            assert s.playing();
            s.pauseOpen=true;
            s.resumed=false;
            s.ready=false;
            s.resumed=true;
            s.ready=true;
            assert !s.playing();
            s.pauseOpen=false;
            assert s.playing();
            s.ready=false;
            assert !s.playing();
            s.ready=true;
            assert s.playing();
            s.end();
            s.resumed=false;
            s.resumed=true;
            assert !s.playing();
        }
        System.out.println("PASS surface-first, resume-first, paused recreation, surface loss, terminal callbacks");
        File root=Files.createTempDirectory("game-lifecycle").toFile();
        PreparedGame g=new PreparedGame(root);
        File save=new File(root,"save0.bin");
        Files.write(save.toPath(),new byte[]{42});
        try {
            assert !g.ready();
            g.reset();
            simulate(g.stage);
            assert !g.ready();
            File source=new File(g.stage,"source.cci");
            Files.createFile(source.toPath());
            try{g.publish();throw new AssertionError();}catch(IOException expected){}
            g.reset();
            assert !source.exists();
            simulate(g.stage);
            g.publish();
            assert g.ready();
            g.reset();
            try{g.publish();throw new AssertionError();}catch(IOException expected){}
            assert g.ready();
            Files.move(g.live.toPath(),g.old.toPath());
            PreparedGame restored=new PreparedGame(root);
            restored.recover();
            assert restored.ready();
            Path live=g.live.toPath(), stage=g.stage.toPath();
            Path stamp=live.resolve(PreparedGame.STAMP), pending=live.resolve(PreparedGame.UPDATING);
            String[] retained={"pack","scene.bin","initial.bin"};
            Object[] keys=new Object[retained.length];
            for(int i=0;i<retained.length;i++){
                Path file=live.resolve(retained[i]);
                keys[i]=Files.readAttributes(file,java.nio.file.attribute.BasicFileAttributes.class).fileKey();
                try(RandomAccessFile out=new RandomAccessFile(file.toFile(),"rw")){
                    out.write(51+i);
                }
            }
            Files.move(stamp,live.resolve("ready-us1-c95570d6-mm10-v1"));
            try(RandomAccessFile oldCode=new RandomAccessFile(live.resolve("arm64.bin").toFile(),"rw")){
                oldCode.setLength(30238768);
            }
            assert !g.ready() && g.canUpgrade();
            g.reset();g.stageUpgrade();simulateCompiler(g);g.publishUpgrade();g.discard();
            assert g.ready() && !g.canUpgrade() && Files.readAllBytes(save.toPath())[0]==42;
            System.out.println("PASS actor visibility migration with save retention");
            Files.move(stamp,live.resolve("ready-us1-2634324d-mm10-v1"));
            try(RandomAccessFile oldCode=new RandomAccessFile(live.resolve("arm64.bin").toFile(),"rw")){
                oldCode.setLength(30238712);
            }
            assert !g.ready() && g.canUpgrade();
            g.reset();g.stageUpgrade();simulateCompiler(g);g.publishUpgrade();g.discard();
            assert g.ready() && !g.canUpgrade();
            Files.move(stamp,live.resolve("ready-us1-2683c59a-mm10-v1"));
            try(RandomAccessFile oldCode=new RandomAccessFile(live.resolve("arm64.bin").toFile(),"rw")){
                oldCode.setLength(30238732);
            }
            assert !g.ready() && g.canUpgrade();
            g.reset();g.stageUpgrade();simulateCompiler(g);g.publishUpgrade();g.discard();
            assert g.ready() && Files.readAllBytes(save.toPath())[0]==42;
            Files.move(stamp,live.resolve("ready-us1-ff5195ae-mm10-v1"));
            try(RandomAccessFile oldCode=new RandomAccessFile(live.resolve("arm64.bin").toFile(),"rw")){
                oldCode.setLength(30238724);
            }
            assert !g.ready() && g.canUpgrade();
            g.reset();g.stageUpgrade();simulateCompiler(g);g.publishUpgrade();g.discard();
            assert g.ready() && !g.canUpgrade();
            assert Files.readAllBytes(save.toPath())[0]==42;
            System.out.println("PASS Fresh 20 stream preparation code-only migration with save retention");
            Files.move(stamp,live.resolve("ready-us1-7a288294-mm10-v1"));
            try(RandomAccessFile oldCode=new RandomAccessFile(live.resolve("arm64.bin").toFile(),"rw")){
                oldCode.setLength(30238504);
            }
            assert !g.ready() && g.canUpgrade();
            g.reset();g.stageUpgrade();simulateCompiler(g);g.publishUpgrade();g.discard();
            assert g.ready() && !g.canUpgrade();
            assert Files.readAllBytes(save.toPath())[0]==42;
            System.out.println("PASS Fresh 19 code-only migration with save retention");
            // Existing Fresh 9 archives require just one compile. A valid
            // old stamp cannot authorize the former dual-view code.
            Files.move(stamp,live.resolve("ready-us1-e24091a1-mm10-v1"));
            try(RandomAccessFile oldCode=new RandomAccessFile(live.resolve("arm64.bin").toFile(),"rw")){
                oldCode.setLength(30238468);
            }
            assert !g.ready() && g.canUpgrade();
            g.reset();g.stageUpgrade();simulateCompiler(g);g.publishUpgrade();g.discard();
            for(int i=0;i<3;i++){
                PreparedGame reopened=new PreparedGame(root);
                reopened.recover();
                assert reopened.ready() && !reopened.canUpgrade();
                assert Files.size(live.resolve("arm64.bin"))==30238780;
                assert Files.readAllBytes(save.toPath())[0]==42;
            }
            System.out.println("PASS Fresh 9 single-screen code migration and three cold reopens");
            // Use the actual Fresh 6 stamp, including an abandoned staging directory.
            Path prior=live.resolve("ready-us1-55fa305e-mm10-v1");
            Files.move(stamp,prior);
            assert !g.ready() && g.canUpgrade();
            Files.createDirectories(stage);
            Files.createFile(stage.resolve("pack"));
            g.reset();
            g.stageUpgrade();
            assert stage.resolve("previous.bin").toFile().length()==5967872;
            assert !Files.exists(stage.resolve("pack")) && !Files.exists(stage.resolve("scene.bin"));
            try{g.publishUpgrade();throw new AssertionError();}catch(IOException expected){}
            g.discard();
            assert g.canUpgrade() && Files.exists(prior);

            // A non-replaceable destination forces failure after entries.bin.
            Files.delete(live.resolve("thumb.txt"));
            Files.createDirectory(live.resolve("thumb.txt"));
            g.reset();g.stageUpgrade();simulateCompiler(g);
            try{g.publishUpgrade();throw new AssertionError();}catch(IOException expected){}
            assert !Files.exists(stage.resolve("entries.bin")) && Files.exists(stage.resolve("arm64.bin"));
            assert Files.exists(pending) && !Files.exists(prior) && !g.ready();
            Files.delete(live.resolve("thumb.txt"));
            PreparedGame retry=new PreparedGame(root);
            assert retry.canUpgrade() && !retry.ready();
            retry.reset();retry.stageUpgrade();simulateCompiler(retry);
            retry.publishUpgrade();retry.discard();
            assert retry.ready() && !retry.canUpgrade() && !Files.exists(pending);
            for(int i=0;i<retained.length;i++){
                Path file=live.resolve(retained[i]);
                assert java.util.Objects.equals(keys[i],Files.readAttributes(file,java.nio.file.attribute.BasicFileAttributes.class).fileKey());
                try(InputStream in=Files.newInputStream(file)){assert in.read()==51+i;}
            }
            assert !g.canUpgrade();
            assert Files.readAllBytes(save.toPath())[0]==42;
            System.out.println("PASS Fresh 6 code-only upgrade, interrupted publish, retry, unchanged archives and original image");
            Files.write(new File(g.live,"scene.bin").toPath(),new byte[0]);
            assert !restored.ready();
            restored.reset();
            simulate(restored.stage);
            restored.publish();
            assert restored.ready() && !g.old.exists();
            assert Files.readAllBytes(save.toPath())[0]==42;
            System.out.println("PASS missing, interrupted, partial, published, rollback, upgrade, truncated, reinstall, save retention");
        }finally{
            try(var tree=Files.walk(root.toPath())){
                for(Path p:tree.sorted(java.util.Comparator.reverseOrder()).toArray(Path[]::new))
                    Files.delete(p);
            }
        }
    }
}
