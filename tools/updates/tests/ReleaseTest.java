// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.updates;

import java.io.*;
import java.nio.file.*;
import org.json.*;

/** Run with -ea on the host with org.json. Optionally supply a directory for a real download test. */
public class ReleaseTest {
    private static final String HASH="sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    interface Test {void run() throws Exception;}
    static void reject(Test test) throws Exception {
        try{test.run();}catch(IOException expected){return;}
        throw new AssertionError("Unexpected acceptance");
    }
    public static void main(String[] args) throws Exception {
        for(String game:new String[]{"MM3D","OOT3D"}){
            String name=game+"-Alpha-0.1.10-Android-arm64.apk";
            String url="https://github.com/joeconsorti/Zelda-3DS-Recompiled/releases/download/v0.1.10-alpha/"+name;
            JSONObject asset=new JSONObject().put("name",name).put("state","uploaded").put("size",3)
                .put("digest",HASH).put("browser_download_url",url);
            JSONArray assets=new JSONArray().put(new JSONObject().put("name","unrelated.zip")).put(asset);
            JSONObject release=new JSONObject().put("draft",false).put("prerelease",false)
                .put("tag_name","v0.1.10-alpha").put("assets",assets);
            assert ReleaseFeed.select(release,game,"Alpha 0.1.10")==null;
            assert ReleaseFeed.select(release,game,"Alpha 0.2.0")==null;
            reject(()->ReleaseFeed.select(release,game.equals("MM3D")?"OOT3D":"MM3D","Alpha 0.1.4"));
            ReleaseFeed r=ReleaseFeed.select(release,game,"Alpha 0.1.9");
            assert r.name.equals(name);
            ByteArrayOutputStream bytes=new ByteArrayOutputStream();
            r.verify(new ByteArrayInputStream("abc".getBytes()),bytes,pct->{assert pct==100;});
            assert bytes.toString().equals("abc");
            for(String bad:new String[]{"ab","abcd","abd"})
                reject(()->r.verify(new ByteArrayInputStream(bad.getBytes()),new ByteArrayOutputStream(),pct->{}));
            asset.put("browser_download_url","https://example.org/"+name);
            reject(()->ReleaseFeed.select(release,game,"Alpha 0.1.4"));
            asset.put("browser_download_url",url);
            release.put("draft",true);
            reject(()->ReleaseFeed.select(release,game,"Alpha 0.1.4"));
            release.put("draft",false);
            assets.put(asset);
            reject(()->ReleaseFeed.select(release,game,"Alpha 0.1.4"));
            System.out.println("PASS "+game+" selection, versions, integrity and refusal cases");
            if(args.length>0){
                ReleaseFeed live=ReleaseFeed.check(game,"Alpha 0.0.0");
                assert live.name.startsWith(game+"-");
                live.download(new File(args[0],live.name),pct->{});
                System.out.println("PASS verified GitHub download "+live.name);
            }
        }
    }
}
