package local.rib.input;
import android.app.Activity;
import android.os.Bundle;
import android.graphics.Color;
import android.text.InputType;
import android.view.*;
import android.widget.*;

/** Local test only. No permissions, no logging and no saved field state. */
public final class InputTest extends Activity {
    private EditText field;
    private TextView status;
    private int keys,drags,ups;
    private boolean replay;
    private static final String EXPECTED="mmmmmmmmasdfasdfasdfasdfA1";
    public void onWindowFocusChanged(boolean focused){
        super.onWindowFocusChanged(focused);
        if(!replay)return;
        java.io.File flag=new java.io.File(getFilesDir(),"focused");
        if(!focused){flag.delete();replay=false;finish();return;}
        try {flag.createNewFile();} catch(java.io.IOException ignored){}
    }
    private int moves,draws,future,maxLag,maxKeyLag,finished;
    private long pending=-1;
    private int frames,late,worst,firstMs,lateAfterFirst,worstAfterFirst,maxDraw;
    private long drawStart;
    private final Runnable publish=new Runnable(){
        public void run(){
            update();
            try {
                java.io.File file=new java.io.File(getFilesDir(),"timing.tmp");
                java.io.DataOutputStream out=new java.io.DataOutputStream(new java.io.FileOutputStream(file));
                try {out.writeBytes(finished+" "+moves+" "+draws+" "+future+" "+maxLag+" "+maxKeyLag+" "+frames+" "+late+" "+worst);}
                finally {out.close();}
                file.renameTo(new java.io.File(getFilesDir(),"timing"));
                if(replay){
                    out=new java.io.DataOutputStream(openFileOutput("phase",MODE_PRIVATE));
                    try {out.writeBytes(firstMs+" "+lateAfterFirst+" "+worstAfterFirst+" "+maxDraw);}
                    finally {out.close();}
                    out=new java.io.DataOutputStream(openFileOutput("score",MODE_PRIVATE));
                    try {out.writeBytes(keys+" "+ups+" "+(EXPECTED.contentEquals(field.getText())?1:0));}
                    finally {out.close();}
                }
            } catch(java.io.IOException ignored){}
        }
    };
    private void deferStats(){
        status.removeCallbacks(publish);
        status.postDelayed(publish,350);
    }
    private int age(long eventTime){
        long dt=android.os.SystemClock.uptimeMillis()-eventTime;
        if(dt< -5)future++;
        return (int)Math.max(0,Math.min(60000,dt));
    }
    private int dp(int d){return (int)(d*getResources().getDisplayMetrics().density+.5f);}
    private TextView label(String text,int size){
        TextView t=new TextView(this);
        t.setText(text);t.setTextSize(size);t.setTextColor(Color.WHITE);
        t.setPadding(dp(12),dp(8),dp(12),dp(8));
        return t;
    }
    private void update(){status.setText("Tasten  "+keys+"     Wischgesten  "+drags);}
    public void onCreate(Bundle b){
        super.onCreate(b);
        replay=getIntent().getBooleanExtra("replay",false);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        LinearLayout page=new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setBackgroundColor(0xff102433);
        TextView title=label("Pre 3   /   Eingabetest",22);
        title.setTextColor(0xff7ee8ca);page.addView(title);
        field=new EditText(this){
            protected void onDraw(android.graphics.Canvas canvas){
                drawStart=android.os.SystemClock.uptimeMillis();
                super.onDraw(canvas);
                if(pending>=0){
                    int ms=age(pending);
                    maxDraw=Math.max(maxDraw,age(drawStart));
                    if(frames==0)firstMs=ms;
                    else {
                        if(ms>50)lateAfterFirst++;
                        worstAfterFirst=Math.max(worstAfterFirst,ms);
                    }
                    frames++;
                    if(ms>50)late++;
                    worst=Math.max(worst,ms);
                    pending=-1;
                    deferStats();
                }
            }
        };
        field.setHint("Hier abc123 tippen");
        field.setSingleLine(true);field.setSaveEnabled(false);
        field.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        page.addView(field);
        status=label("",15);update();page.addView(status);
        ScrollView scroll=new ScrollView(this){
            boolean counted,held;
            protected void dispatchDraw(android.graphics.Canvas c){
                super.dispatchDraw(c);
                if(held)draws++;
            }
            public boolean dispatchTouchEvent(MotionEvent e){
                int a=e.getAction();
                if(a==MotionEvent.ACTION_DOWN){counted=false;held=true;}
                if(a==MotionEvent.ACTION_MOVE){moves++;maxLag=Math.max(maxLag,age(e.getEventTime()));}
                if(a==MotionEvent.ACTION_UP || a==MotionEvent.ACTION_CANCEL){
                    held=false;finished++;deferStats();
                }
                return super.dispatchTouchEvent(e);
            }
            protected void onScrollChanged(int x,int y,int oldX,int oldY){
                super.onScrollChanged(x,y,oldX,oldY);
                if(!counted && y!=oldY){counted=true;drags++;update();}
            }
        };
        LinearLayout list=new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        for(int i=1;i<=30;i++){
            TextView row=label(i==1?"1    Hier nach oben wischen":i+"    Zeile",18);
            row.setBackgroundColor(i%2==0?0xff183646:0xff204456);
            list.addView(row,-1,dp(52));
        }
        scroll.addView(list);
        page.addView(scroll,new LinearLayout.LayoutParams(-1,0,1));
        Button done=new Button(this);done.setText("Zum Startbildschirm");
        done.setOnClickListener(new View.OnClickListener(){public void onClick(View v){finish();}});
        page.addView(done);
        setContentView(page);field.requestFocus();
    }
    public boolean dispatchKeyEvent(KeyEvent e){
        if(replay && e.getAction()==KeyEvent.ACTION_UP && e.getDeviceId()==0){ups++;deferStats();}
        if(status!=null && e.getAction()==KeyEvent.ACTION_DOWN && e.getRepeatCount()==0 &&
           e.getDeviceId()==0){
            keys++;
            maxKeyLag=Math.max(maxKeyLag,age(e.getEventTime()));
            if(pending<0)pending=e.getEventTime();
            field.invalidate();
            deferStats();
        }
        return super.dispatchKeyEvent(e);
    }
    protected void onPause(){pending=-1;field.setText("");super.onPause();}
}
