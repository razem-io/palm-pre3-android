import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.util.Base64;
import java.io.ByteArrayOutputStream;

public class CanvasProbe {
    static Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG);
    static void text(Canvas c,String s,int x,int y,int size,int color,boolean bold){
        pen.setColor(color);
        pen.setTypeface(bold ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        pen.setTextSize(size);
        c.drawText(s,x,y,pen);
    }
    public static void main(String[] args) throws Exception {
        AndroidSmoke.main(args);
        boolean device=args.length==1 && "panel".equals(args[0]);
        Bitmap b = Bitmap.createBitmap(480,800,Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(b);
        c.drawColor(0xff112331);
        int mint=0xff86e8c9, white=0xfff1f8fa, grey=0xffadc3d0;
        text(c,"HP PRE 3     /     ARMv7",32,62,20,mint,true);
        text(c,"Android 4.1.2",30,162,52,white,true);
        text(c,device ? "Grafiktest im RAM" : "Grafiktest im Emulator",32,206,25,grey,false);
        pen.setColor(mint);
        c.drawRect(32,252,116,259,pen);
        String[] labels={"Laufzeit","Grafik","Bildgröße"};
        String[] values={System.getProperty("java.vm.name"),"Android Canvas",b.getWidth()+" × "+b.getHeight()};
        for(int i=0;i<3;i++){
            int y=340+115*i;
            text(c,labels[i],32,y,21,grey,false);
            text(c,values[i],32,y+40,30,white,true);
        }
        text(c,"JELLY BEAN     /     API 16",32,744,19,mint,true);
        if(b.getPixel(40,255)!=mint || b.getPixel(0,0)!=0xff112331) throw new AssertionError();
        if(device){
            int[] row=new int[480];
            java.io.DataOutputStream file=new java.io.DataOutputStream(
                new java.io.BufferedOutputStream(new java.io.FileOutputStream("/data/frame.argb")));
            for(int y=0;y<800;y++) {
                b.getPixels(row,0,480,0,y,480,1);
                for(int pixel:row) file.writeInt(pixel);
            }
            file.close();
            System.out.println("PRE3_CANVAS_RAW_OK");
            return;
        }
        ByteArrayOutputStream os=new ByteArrayOutputStream();
        if(!b.compress(Bitmap.CompressFormat.PNG,100,os)) throw new AssertionError();
        String data=Base64.encodeToString(os.toByteArray(),Base64.NO_WRAP);
        for(int i=0;i<data.length();i+=384) System.out.println("FRAME "+data.substring(i,Math.min(i+384,data.length())));
        System.out.println("PRE3_CANVAS_OK "+os.size());
    }
}
