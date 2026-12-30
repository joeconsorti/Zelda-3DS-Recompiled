// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import java.io.IOException;
import java.io.InputStream;

/** Decode the shared 4K painting once, without resource density scaling. */
final class MapArtwork {
    static Bitmap load(Context context){
        try(InputStream in=context.getAssets().open("map/termina.png")){
            Bitmap image=BitmapFactory.decodeStream(in);
            if(image==null)throw new IOException("Invalid map bitmap");
            image.prepareToDraw();
            return image;
        }catch(IOException error){
            android.util.Log.e("Termina","Cannot read packaged world map",error);
            return null;
        }
    }
}
