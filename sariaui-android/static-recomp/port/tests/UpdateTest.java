// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.offlineupdate;

import java.io.*;
import java.util.zip.ZipFile;

// Read the payload directly from the signed updater. Exercise the same
// streaming verifier and writer used by PackageInstaller on Android.
public final class UpdateTest {
    public static void main(String[] args) throws Exception {
        try(ZipFile apk=new ZipFile(args[0]);
            RandomAccessFile base=new RandomAccessFile(args[1],"r");
            InputStream input=apk.getInputStream(apk.getEntry("assets/update.bin"));
            OutputStream output=new FileOutputStream(args[2])){
            Delta delta=new Delta(input);
            int[] last={-1};
            delta.write(base,output,percent->{
                if(percent<=last[0]||percent>100)throw new AssertionError("Invalid progress");
                last[0]=percent;
            });
            if(last[0]!=100)throw new AssertionError("Incomplete update");
        }
    }
}
