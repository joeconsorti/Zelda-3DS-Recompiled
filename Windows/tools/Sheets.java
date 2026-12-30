// SPDX-License-Identifier: GPL-2.0-or-later
// Build-time Java2D adapter for the app's InventoryArt. The resulting ZIP
// contains drawn UI furniture only. Game item art is supplied at runtime.
import java.awt.*;
import java.awt.geom.*;
import java.awt.image.*;
import java.io.*;
import java.nio.*;
import java.util.zip.*;
import static java.lang.Math.*;

class Sheets {
    public static void main(String[] args) throws Exception {
        Typeface face=new Typeface();
        face.font=Font.createFont(Font.TRUETYPE_FONT,new File(args[0]));
        var art=new InventoryArt(face);
        try(var zip=new ZipOutputStream(new FileOutputStream(args[1]))){
            for(int page:new int[]{1,2,3,4,11}){
                var image=new BufferedImage(2048,1200,BufferedImage.TYPE_INT_ARGB);
                var canvas=new Canvas(image);
                art.drawSheet(canvas,page);
                canvas.g.dispose();
                int[] pixels=((DataBufferInt)image.getRaster().getDataBuffer()).getData();
                var buf=ByteBuffer.allocate(pixels.length*4).order(ByteOrder.LITTLE_ENDIAN);
                buf.asIntBuffer().put(pixels);
                zip.putNextEntry(new ZipEntry(Integer.toString(page)));
                zip.write(buf.array());zip.closeEntry();
            }
        }
    }
}
class Typeface {Font font;}
class Path extends Path2D.Float {void close(){closePath();}void cubicTo(float a,float b,float c,float d,float e,float f){curveTo(a,b,c,d,e,f);}}
class RectF extends Rectangle2D.Float {void set(float a,float b,float c,float d){setRect(a,b,c-a,d-b);}}
class Shader {enum TileMode{CLAMP} java.awt.Paint brush;}
class LinearGradient extends Shader {
    LinearGradient(float x,float y,float a,float b,int start,int end,TileMode mode){
        brush=new GradientPaint(x,y,new Color(start,true),a,b,new Color(end,true));
    }
}
class RadialGradient extends Shader {
    RadialGradient(float x,float y,float r,int start,int end,TileMode mode){
        brush=new RadialGradientPaint(x,y,r,new float[]{0,1},new Color[]{new Color(start,true),new Color(end,true)});
    }
}
class Paint {
    static final int ANTI_ALIAS_FLAG=1;
    enum Align{CENTER} enum Style{FILL,STROKE} enum Join{ROUND}
    float stroke=1;
    java.awt.Paint brush;
    Font face;
    Style style;
    static final FontRenderContextDummy context=new FontRenderContextDummy();
    static class FontRenderContextDummy extends java.awt.font.FontRenderContext {
        FontRenderContextDummy(){super(null,true,true);}
    }
    Paint(int flags){}
    void setColor(int c){brush=new Color(c,true);}
    void setShader(Shader s){if(s!=null)brush=s.brush;}
    void setStyle(Style s){style=s;}
    void setStrokeJoin(Join j){}
    void setStrokeWidth(float w){stroke=w;}
    void setTypeface(Typeface t){face=t.font;}
    void setTextAlign(Align a){}
    void setTextSize(float size){face=face.deriveFont(size);}
    float measureText(String s){return (float)face.getStringBounds(s,context).getWidth();}
    float ascent(){return -face.getLineMetrics("Ag",context).getAscent();}
    float descent(){return face.getLineMetrics("Ag",context).getDescent();}
}
class Canvas {
    Graphics2D g;
    java.util.ArrayDeque<Graphics2D> stack=new java.util.ArrayDeque<>();
    Canvas(BufferedImage img){
        g=img.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_ANTIALIASING,RenderingHints.VALUE_ANTIALIAS_ON);
        g.setRenderingHint(RenderingHints.KEY_FRACTIONALMETRICS,RenderingHints.VALUE_FRACTIONALMETRICS_ON);
    }
    void save(){stack.push(g);g=(Graphics2D)g.create();}
    void restore(){g.dispose();g=stack.pop();}
    void scale(float a,float b){g.scale(a,b);}
    void translate(float a,float b){g.translate(a,b);}
    void rotate(float degrees){g.rotate(toRadians(degrees));}
    void clipRect(int a,int b,int c,int d){g.clipRect(a,b,c-a,d-b);}
    void drawPath(Shape s,Paint p){
        g.setPaint(p.brush);
        if(p.style==Paint.Style.FILL)g.fill(s);
        else {g.setStroke(new BasicStroke(p.stroke,BasicStroke.CAP_BUTT,BasicStroke.JOIN_ROUND));g.draw(s);}
    }
    void drawCircle(float x,float y,float r,Paint p){drawPath(new Ellipse2D.Float(x-r,y-r,2*r,2*r),p);}
    void drawLine(float x,float y,float u,float v,Paint p){drawPath(new Line2D.Float(x,y,u,v),p);}
    void drawRect(float x,float y,float u,float v,Paint p){drawPath(new Rectangle2D.Float(x,y,u-x,v-y),p);}
    void drawRoundRect(RectF r,float u,float v,Paint p){
        drawPath(new RoundRectangle2D.Float(r.x,r.y,r.width,r.height,2*u,2*v),p);
    }
    void drawText(String s,float x,float y,Paint p){
        g.setPaint(p.brush);g.setFont(p.face);g.drawString(s,x-p.measureText(s)/2,y);
    }
}
