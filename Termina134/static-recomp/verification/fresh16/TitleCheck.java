package org.saria.termina;

import java.awt.Font;
import java.awt.font.FontRenderContext;
import java.io.File;

public class TitleCheck {
    public static void main(String[] args)throws Exception{
        Font font=Font.createFont(Font.TRUETYPE_FONT,new File(args[0]));
        FontRenderContext context=new FontRenderContext(null,true,true);
        String title="Majora’s Mask 3D";
        if(font.canDisplayUpTo(title)!=-1)throw new AssertionError();
        int count=0;
        for(int[] screen:new int[][]{{640,360},{1280,966},{2448,1848},{1848,2448},{1080,2340},{720,480},{320,480}}){
            int w=screen[0],h=screen[1];
            for(float density:new float[]{1,1.5f,2,2.625f,3,4}){
                int width=Math.min(Math.round(390*density),Math.round(w*(h>w?.88f:.475f)));
                int height=Math.min(Math.round(width*.3f),h/4);
                int px=TitleFit.fit(width,height,n->{
                    Font scaled=font.deriveFont((float)n);
                    double advance=scaled.getStringBounds(title,context).getWidth()+.01*n*title.length();
                    return advance<=width*.94 && scaled.getLineMetrics(title,context).getHeight()<=height*.9;
                });
                Font actual=font.deriveFont((float)px);
                double advance=actual.getStringBounds(title,context).getWidth()+.01*px*title.length();
                if(advance>width*.94 || actual.getLineMetrics(title,context).getHeight()>height*.9)throw new AssertionError();
                ++count;
            }
        }
        System.out.println("PASS "+font.getFontName()+" complete title, "+count+" size/density pairs");
    }
}
