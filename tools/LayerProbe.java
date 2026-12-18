import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.view.Surface;
import java.lang.reflect.Constructor;

public class LayerProbe {
    static Object session;
    static Surface create(String name, int width, int height, int index, int x, int y) throws Exception {
        Class<?> kind = session.getClass();
        Class<?> i = Integer.TYPE;
        Constructor<Surface> ctor = Surface.class.getConstructor(kind,i,String.class,i,i,i,i,i);
        Surface s = ctor.newInstance(session,android.os.Process.myPid(),name,0,width,height,1,0);
        Surface.class.getMethod("openTransaction").invoke(null);
        try {
            Surface.class.getMethod("setLayer",i).invoke(s,index);
            Surface.class.getMethod("setPosition",i,i).invoke(s,x,y);
            Surface.class.getMethod("show").invoke(s);
        } finally { Surface.class.getMethod("closeTransaction").invoke(null); }
        return s;
    }
    public static void main(String[] args) throws Exception {
        session=Class.forName("android.view.SurfaceSession").newInstance();
        Surface back=create("Pre3Background",480,800,100,0,0);
        Canvas c=back.lockCanvas(null);
        Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        c.drawColor(0xff112331);
        p.setColor(0xff86e8c9); p.setTextSize(21); p.setTypeface(Typeface.DEFAULT_BOLD);
        c.drawText("HP PRE 3     /     ARMv7",32,62,p);
        p.setColor(0xfff1f8fa); p.setTextSize(52);
        c.drawText("Android 4.1.2",30,162,p);
        p.setTextSize(27);p.setTypeface(Typeface.DEFAULT);
        c.drawText("SurfaceFlinger",32,207,p);
        p.setTextSize(22);
        c.drawText("Zwei Android-Ebenen",32,286,p);
        c.drawText("Jelly Bean    /    API 16",32,715,p);
        back.unlockCanvasAndPost(c);
        Surface top=create("Pre3Status",416,148,101,32,325);
        c=top.lockCanvas(null);
        c.drawColor(0xff86e8c9);
        p.setColor(0xff112331);p.setTextSize(30);p.setTypeface(Typeface.DEFAULT_BOLD);
        c.drawText("Android Canvas",24,65,p);
        p.setTextSize(22);p.setTypeface(Typeface.DEFAULT);
        c.drawText("480 × 800 Pixel",24,108,p);
        top.unlockCanvasAndPost(c);
        System.out.println("PRE3_LAYERS_POSTED");
        Thread.sleep(15000);
        Surface.class.getMethod("release").invoke(top);Surface.class.getMethod("release").invoke(back);
    }
}
