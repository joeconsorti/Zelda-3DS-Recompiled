// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.updates;

import java.io.*;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.regex.Pattern;
import javax.net.ssl.HttpsURLConnection;
import org.json.JSONArray;
import org.json.JSONObject;

/** HTTPS and package selection shared by both Android launchers. */
final class ReleaseFeed {
    private static final String REPO="joeconsorti/Zelda-3DS-Recompiled";
    private static final String ENDPOINT="https://api.github.com/repos/"+REPO+"/releases/latest";
    private static final Pattern VERSION=Pattern.compile("(0|[1-9][0-9]{0,2})(?:\\.(0|[1-9][0-9]{0,2})){2}");
    final String version, name, url, digest;
    final int size;

    static int number(String version) throws IOException {
        if(!VERSION.matcher(version).matches()) throw new IOException("Invalid version");
        int value=0;
        for(String part:version.split("\\.")) value=value*1000+Integer.parseInt(part);
        return value;
    }

    static ReleaseFeed select(JSONObject release,String game,String installed) throws Exception {
        if(!("MM3D".equals(game)||"OOT3D".equals(game)) || release.getBoolean("draft") ||
           release.getBoolean("prerelease") || !installed.startsWith("Alpha "))
            throw new IOException("Unknown release channel");
        String tag=release.getString("tag_name");
        if(!tag.startsWith("v")||!tag.endsWith("-alpha")) throw new IOException("Invalid release");
        String version=tag.substring(1,tag.length()-6);
        if(number(version)<=number(installed.substring(6))) return null;
        String name=game+"-Alpha-"+version+"-Android-arm64.apk";
        String url="https://github.com/"+REPO+"/releases/download/"+tag+"/"+name;
        JSONArray assets=release.getJSONArray("assets");
        ReleaseFeed selected=null;
        for(int i=0;i<assets.length();i++){
            JSONObject a=assets.getJSONObject(i);
            if(!name.equals(a.getString("name"))) continue;
            if(selected!=null || !"uploaded".equals(a.getString("state")) || !url.equals(a.getString("browser_download_url")))
                throw new IOException("Invalid asset");
            selected=new ReleaseFeed(version,name,url,a.getString("digest"),a.getLong("size"));
        }
        if(selected==null) throw new IOException("No matching APK");
        return selected;
    }

    private ReleaseFeed(String v,String n,String u,String d,long length) throws IOException {
        if(!d.matches("sha256:[0-9a-f]{64}") || length<=0 || length>512*1024*1024)
            throw new IOException("Invalid download metadata");
        version=v; name=n; url=u; digest=d.substring(7); size=(int)length;
    }

    private static HttpsURLConnection open(String url,boolean asset) throws IOException {
        for(int i=0;i<4;i++){
            HttpsURLConnection c=(HttpsURLConnection)new URL(url).openConnection();
            c.setInstanceFollowRedirects(false);
            c.setUseCaches(false);
            c.setConnectTimeout(7000);
            c.setReadTimeout(asset?25000:8000);
            c.setRequestProperty("User-Agent","Zelda-3DS-Recompiled-Launcher");
            c.setRequestProperty("Accept",asset?"application/octet-stream":"application/vnd.github+json");
            c.setRequestProperty("Accept-Encoding","identity");
            boolean ready=false;
            try{
                int code=c.getResponseCode();
                if(code==200){ready=true;return c;}
                String to=c.getHeaderField("Location");
                if(!asset || !(code==301||code==302||code==303||code==307||code==308) || to==null ||
                   !(to.startsWith("https://release-assets.githubusercontent.com/") ||
                     to.startsWith("https://objects.githubusercontent.com/")))
                    throw new IOException("GitHub unavailable");
                url=to;
            } finally { if(!ready)c.disconnect(); }
        }
        throw new IOException("Too many redirects");
    }

    static ReleaseFeed check(String game,String installed) throws Exception {
        HttpsURLConnection c=open(ENDPOINT,false);
        try(InputStream in=c.getInputStream()){
            ByteArrayOutputStream body=new ByteArrayOutputStream();
            byte[] buf=new byte[8192];
            for(int n;(n=in.read(buf))!=-1;){
                if(body.size()+n>1048576) throw new IOException("Response too large");
                body.write(buf,0,n);
            }
            return select(new JSONObject(new String(body.toByteArray(),StandardCharsets.UTF_8)),game,installed);
        } finally {c.disconnect();}
    }

    interface Progress {void percent(int value);}
    void download(File dest,Progress callback) throws Exception {
        HttpsURLConnection c=open(url,true);
        try(InputStream in=c.getInputStream(); OutputStream out=new FileOutputStream(dest)){
            verify(in,out,callback);
        } finally {c.disconnect();}
    }
    void verify(InputStream in,OutputStream out,Progress callback) throws Exception {
        MessageDigest sha=MessageDigest.getInstance("SHA-256");
        byte[] buf=new byte[65536];
        int count=0,last=-1;
        for(int n;(n=in.read(buf))!=-1;){
            count+=n;
            if(count>size) throw new IOException("Oversized download");
            sha.update(buf,0,n);
            out.write(buf,0,n);
            int pct=(int)(100L*count/size);
            if(pct!=last){last=pct;callback.percent(pct);}
        }
        if(count!=size) throw new IOException("Incomplete download");
        byte[] bytes=sha.digest();
        for(int i=0;i<bytes.length;i++)
            if((bytes[i]&255)!=Integer.parseInt(digest.substring(2*i,2*i+2),16))
                throw new IOException("APK digest mismatch");
    }
}
