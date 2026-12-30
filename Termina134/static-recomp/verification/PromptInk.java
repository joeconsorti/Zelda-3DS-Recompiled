// SPDX-License-Identifier: GPL-2.0-or-later
// Regenerate the five auxiliary panes outside the A/B tracks with
// java -Djava.awt.headless=true verification/PromptInk.java
import java.awt.*;
import java.awt.image.BufferedImage;
import java.io.*;
import java.util.zip.DeflaterOutputStream;

class PromptInk {
    public static void main(String[] args) throws Exception {
        Font font=Font.createFont(Font.TRUETYPE_FONT,
                new File("vendor/dekui/externals/rocknroll-one/latin.ttf")).deriveFont(56f);
        try(OutputStream dest=new DeflaterOutputStream(new FileOutputStream("verification/prompt_ink.bin"))){
            for(String[] words:new String[][]{
                    {"Tatl","Alarm","Hint","View","Return"},
                    {"Taya","Rappel","Indice","Vue","Retour"},
                    {"Taya","Alarma","Pista","Ver","Volver"}}){
                for(int i=0;i<words.length;i++){
                    int w=(i<3?64:48)*4,h=16*4;
                    BufferedImage image=new BufferedImage(w,h,BufferedImage.TYPE_INT_ARGB);
                    Graphics2D g=image.createGraphics();
                    g.setRenderingHint(RenderingHints.KEY_ANTIALIASING,RenderingHints.VALUE_ANTIALIAS_ON);
                    Shape outline=font.createGlyphVector(g.getFontRenderContext(),words[i]).getOutline();
                    Rectangle box=outline.getBounds();
                    double sy=(h-14.)/box.height,sx=Math.min(sy,(w-14.)/box.width);
                    g.translate(i<3?7:w*.5,h*.5);
                    g.scale(sx,sy);
                    g.translate(i<3?-box.x:-box.getCenterX(),-box.getCenterY());
                    g.setStroke(new BasicStroke(9,BasicStroke.CAP_ROUND,BasicStroke.JOIN_ROUND));
                    g.setColor(Color.BLACK);g.draw(outline);
                    g.setColor(Color.WHITE);g.fill(outline);g.dispose();
                    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                        int pixel=image.getRGB(x,y);
                        dest.write(pixel&255);dest.write(pixel>>>24);
                    }
                }
            }
        }
    }
}
