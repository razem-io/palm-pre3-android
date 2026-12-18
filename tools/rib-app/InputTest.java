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
    private int keys,drags;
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
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        LinearLayout page=new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setBackgroundColor(0xff102433);
        TextView title=label("Pre 3   /   Eingabetest",22);
        title.setTextColor(0xff7ee8ca);page.addView(title);
        field=new EditText(this);
        field.setHint("Hier abc123 tippen");
        field.setSingleLine(true);field.setSaveEnabled(false);
        field.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        page.addView(field);
        status=label("",15);update();page.addView(status);
        ScrollView scroll=new ScrollView(this){
            boolean counted;
            public boolean dispatchTouchEvent(MotionEvent e){
                if(e.getAction()==MotionEvent.ACTION_DOWN)counted=false;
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
        if(status!=null && e.getAction()==KeyEvent.ACTION_DOWN && e.getRepeatCount()==0 &&
           e.getDeviceId()==0){keys++;update();}
        return super.dispatchKeyEvent(e);
    }
    protected void onPause(){field.setText("");super.onPause();}
}
