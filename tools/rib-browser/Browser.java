package local.rib.browser;
import android.app.Activity;
import android.content.*;
import android.graphics.Bitmap;
import android.os.*;
import android.text.InputType;
import android.view.*;
import android.view.inputmethod.*;
import android.webkit.*;
import android.webkit.CookieManager;
import android.widget.*;
import java.io.*;
import java.net.*;
import java.util.*;
import java.util.concurrent.*;
import javax.net.ssl.*;

/** Address bar and WebView. Pages are fetched here, because the 2012 network
 *  stack behind WebView cannot use TLS 1.2. Nothing is logged. */
public final class Browser extends Activity {
    private static final int LIMIT=6<<20;
    private static final String START="<html><body style='font-family:sans-serif;text-align:center;color:#777;padding-top:40px'>Adresse oder Suchbegriff oben eingeben</body></html>";
    private static final class Page {
        String url,type,charset;
        byte[] body;
        WebResourceResponse response(){return new WebResourceResponse(type,charset,new ByteArrayInputStream(body));}
    }
    /** An own name. Google refuses about half of all searches from the stock Android 4.1 name. */
    private static final String AGENT="Mozilla/5.0 (Linux; Android 4.1.2; Pre 3) AppleWebKit/534.30 (KHTML, like Gecko) PreBrowser/1.0 Mobile";
    private static final String POST="pre3-post:";
    /** WebView hides POST bodies from the app, so the page hands them over through prompt().
     *  A JavaScript interface would let any page run code on Android 4.1.
     *  No percent signs here, because javascript: addresses are decoded first. */
    private static final String FORMS="javascript:(function(){if(window.pre3forms)return;window.pre3forms=1;var last=null;"
        +"function send(f,b){if((f.getAttribute('method')||'').toLowerCase()!='post')return false;"
        +"var a=document.createElement('a');a.href=(b&&b.getAttribute('formaction'))||f.getAttribute('action')||location.href;"
        +"var o=[],space=String.fromCharCode(37)+'20';function q(x){return encodeURIComponent(x).split(space).join('+')}"
        +"function put(n,v){o.push(q(n)+'='+q(v))}"
        +"for(var i=0;i<f.elements.length;i++){var e=f.elements[i],t=(e.type||'').toLowerCase();"
        +"if(!e.name||e.disabled)continue;"
        +"if(t=='file'){if(e.value){alert('Datei-Upload wird nicht unterst\u00fctzt');return true}continue}"
        +"if((t=='submit'||t=='image'||t=='button'||t=='reset')&&e!==b)continue;"
        +"if((t=='checkbox'||t=='radio')&&!e.checked)continue;"
        +"if(t=='select-multiple'){for(var k=0;k<e.options.length;k++)if(e.options[k].selected)put(e.name,e.options[k].value);continue}"
        +"put(e.name,e.value)}"
        +"prompt('"+POST+"'+JSON.stringify([a.href,o.join('&')]));return true}"
        +"document.addEventListener('click',function(e){var n=e.target;"
        +"while(n&&n.nodeType==1&&!/^(BUTTON|INPUT)$/.test(n.tagName))n=n.parentNode;last=n&&n.nodeType==1?n:null},true);"
        +"window.addEventListener('submit',function(e){if(!e.defaultPrevented&&send(e.target,last))e.preventDefault();last=null},false);"
        +"var old=HTMLFormElement.prototype.submit;"
        +"HTMLFormElement.prototype.submit=function(){if(!send(this,null))old.call(this)}})()";
    private final ExecutorService pool=Executors.newFixedThreadPool(4);
    private final Map<String,Page> ready=new ConcurrentHashMap<String,Page>();
    private WebView web;
    private EditText address;
    private ProgressBar progress;
    private SSLSocketFactory tls;
    private int request;

    /** Plain words become a search. Hosts without a scheme use HTTPS. */
    static String target(String s){
        s=s.trim();
        if(s.matches("(?i)https?://.+"))return s;
        if(s.matches("[^\\s/]+\\.[^\\s/.]+\\.?(:\\d+)?([/?#]\\S*)?"))return "https://"+s;
        try {return "https://www.bing.com/search?q="+URLEncoder.encode(s,"UTF-8");}
        catch(UnsupportedEncodingException e){throw new AssertionError(e);}
    }
    private Page fetch(String url) throws IOException {return fetch(url,null,null);}
    /** The body is form data. Redirects after a POST continue as GET, except 307 and 308. */
    private Page fetch(String url,String body,String from) throws IOException {
        for(int hop=0;hop<10;hop++){
            URL u=new URL(url);
            if(!u.getProtocol().equals("http") && !u.getProtocol().equals("https"))throw new IOException("Adresse nicht unterstützt");
            HttpURLConnection c=(HttpURLConnection)u.openConnection();
            try {
                if(c instanceof HttpsURLConnection)((HttpsURLConnection)c).setSSLSocketFactory(tls);
                c.setInstanceFollowRedirects(false);
                c.setConnectTimeout(15000);
                c.setReadTimeout(20000);
                c.setRequestProperty("User-Agent",AGENT);
                c.setRequestProperty("Accept-Language","de,en;q=0.7");
                String cookie=CookieManager.getInstance().getCookie(url);
                if(cookie!=null)c.setRequestProperty("Cookie",cookie);
                if(body!=null){
                    byte[] data=body.getBytes("UTF-8");
                    c.setRequestMethod("POST");
                    c.setDoOutput(true);
                    c.setFixedLengthStreamingMode(data.length);
                    c.setRequestProperty("Content-Type","application/x-www-form-urlencoded");
                    if(from!=null){c.setRequestProperty("Origin",from);c.setRequestProperty("Referer",from+"/");}
                    OutputStream out=c.getOutputStream();
                    out.write(data);
                    out.close();
                }
                int code=c.getResponseCode();
                for(Map.Entry<String,List<String>> h:c.getHeaderFields().entrySet())
                    if("Set-Cookie".equalsIgnoreCase(h.getKey()))
                        for(String v:h.getValue())CookieManager.getInstance().setCookie(url,v);
                String next=c.getHeaderField("Location");
                if(code>=300 && code<400 && code!=304 && next!=null){
                    url=new URL(u,next).toString();
                    if(code!=307 && code!=308)body=null;
                    continue;
                }
                Page p=new Page();
                p.url=url;
                String type=c.getContentType();
                if(type==null)type="text/html";
                String[] parts=type.split(";");
                p.type=parts[0].trim().toLowerCase(Locale.US);
                for(String part:parts){
                    part=part.trim();
                    if(part.toLowerCase(Locale.US).startsWith("charset="))p.charset=part.substring(8).replace("\"","").trim();
                }
                InputStream in=code>=400?c.getErrorStream():c.getInputStream();
                ByteArrayOutputStream out=new ByteArrayOutputStream();
                if(in!=null){
                    byte[] b=new byte[16384];
                    for(int n;(n=in.read(b))>0;){
                        out.write(b,0,n);
                        if(out.size()>LIMIT)throw new IOException("Inhalt zu groß");
                    }
                    in.close();
                }
                p.body=out.toByteArray();
                return p;
            } finally {c.disconnect();}
        }
        throw new IOException("Zu viele Weiterleitungen");
    }
    /** Resolve redirects before WebView sees the address, so relative links work. */
    private void open(String url){open(url,null,null);}
    private void open(final String url,final String body,final String from){
        final int id=++request;
        address.setText(url);
        address.clearFocus();
        ((InputMethodManager)getSystemService(INPUT_METHOD_SERVICE)).hideSoftInputFromWindow(address.getWindowToken(),0);
        progress.setIndeterminate(true);
        progress.setVisibility(View.VISIBLE);
        pool.execute(new Runnable(){public void run(){
            Page page=null;
            String problem=null,detail="";
            try {
                page=fetch(url,body,from);
                if(!page.type.startsWith("text/") && !page.type.startsWith("image/") && !page.type.contains("xml") && !page.type.contains("json"))
                    problem="Dateityp nicht unterstützt: "+page.type;
            } catch(UnknownHostException e){problem="Server nicht gefunden. WLAN verbunden?";detail=String.valueOf(e);}
            catch(SSLException e){problem="Sichere Verbindung nicht möglich. Die Seite verlangt neuere Verschlüsselung, oder Datum und Uhrzeit sind falsch.";detail=e+(e.getCause()==null?"":"\n"+e.getCause());}
            catch(Exception e){problem="Seite nicht geladen.";detail=String.valueOf(e);}
            final Page result=page;
            final String message=problem,reason=detail;
            runOnUiThread(new Runnable(){public void run(){
                if(id!=request || isFinishing())return;
                progress.setIndeterminate(false);
                if(message!=null){
                    progress.setVisibility(View.GONE);
                    web.loadDataWithBaseURL(null,"<html><meta name='viewport' content='width=device-width'><body style='font-family:sans-serif;padding:16px'><h3>"
                        +android.text.TextUtils.htmlEncode(message)+"</h3><p style='color:#777;word-wrap:break-word'>"
                        +android.text.TextUtils.htmlEncode(reason)+"</p></body></html>","text/html","UTF-8",null);
                    return;
                }
                ready.clear();
                ready.put(plain(result.url),result);
                web.loadUrl(result.url);
            }});
        }});
    }
    private static String plain(String url){
        int i=url.indexOf('#');
        return i<0?url:url.substring(0,i);
    }
    private static String guess(String url){
        String p=path(url);
        if(p.endsWith(".css"))return "text/css";
        if(p.endsWith(".js"))return "application/javascript";
        if(p.endsWith(".png"))return "image/png";
        if(p.endsWith(".jpg") || p.endsWith(".jpeg"))return "image/jpeg";
        if(p.endsWith(".gif"))return "image/gif";
        return null;
    }
    private static String path(String url){
        String p=android.net.Uri.parse(url).getPath();
        return p==null?"":p.toLowerCase(Locale.US);
    }
    /** Fetch in parallel, block only the reader. WebView asks on its core thread. */
    private final class Later extends InputStream {
        private final Future<Page> job;
        private InputStream in;
        Later(Future<Page> job){this.job=job;}
        private InputStream in(){
            if(in==null){
                try {in=new ByteArrayInputStream(job.get().body);}
                catch(Exception e){in=new ByteArrayInputStream(new byte[0]);}
            }
            return in;
        }
        public int read() throws IOException {return in().read();}
        public int read(byte[] b,int off,int n) throws IOException {return in().read(b,off,n);}
        public int available() throws IOException {return in().available();}
        public void close(){job.cancel(true);}
    }
    private Future<Page> start(final String url){
        return pool.submit(new Callable<Page>(){public Page call() throws Exception {return fetch(url);}});
    }
    private final class Client extends WebViewClient {
        public boolean shouldOverrideUrlLoading(WebView v,String url){
            if(url.startsWith("http:") || url.startsWith("https:"))open(url);
            else Toast.makeText(Browser.this,"Link nicht unterstützt",Toast.LENGTH_SHORT).show();
            return true;
        }
        public WebResourceResponse shouldInterceptRequest(WebView v,String url){
            if(!url.startsWith("http:") && !url.startsWith("https:"))return null;
            Page page=ready.remove(plain(url));
            if(page!=null)return page.response();
            String type=guess(url);
            Future<Page> job=start(url);
            if(type!=null)return new WebResourceResponse(type,null,new Later(job));
            try {return job.get(40,TimeUnit.SECONDS).response();}
            catch(Exception e){
                job.cancel(true);
                return new WebResourceResponse("text/plain","UTF-8",new ByteArrayInputStream(new byte[0]));
            }
        }
        public void onPageFinished(WebView v,String url){v.loadUrl(FORMS);}
        public void onPageStarted(WebView v,String url,Bitmap icon){if(url.startsWith("http"))address.setText(url);}
    }
    public void onCreate(Bundle state){
        super.onCreate(state);
        try {tls=new Tls();} catch(java.security.GeneralSecurityException e){throw new IllegalStateException(e);}
        CookieSyncManager.createInstance(this);
        LinearLayout root=new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        LinearLayout bar=new LinearLayout(this);
        address=new EditText(this);
        address.setSingleLine(true);
        address.setHint("Adresse oder Suche");
        address.setSelectAllOnFocus(true);
        address.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_VARIATION_URI);
        address.setImeOptions(EditorInfo.IME_ACTION_GO);
        address.setOnEditorActionListener(new TextView.OnEditorActionListener(){
            public boolean onEditorAction(TextView t,int action,KeyEvent e){
                if(e==null || e.getAction()==KeyEvent.ACTION_DOWN)go();
                return true;
            }
        });
        Button go=new Button(this);
        go.setText("Los");
        go.setOnClickListener(new View.OnClickListener(){public void onClick(View v){go();}});
        bar.addView(address,new LinearLayout.LayoutParams(0,-2,1));
        bar.addView(go,new LinearLayout.LayoutParams(-2,-2));
        root.addView(bar,new LinearLayout.LayoutParams(-1,-2));
        progress=new ProgressBar(this,null,android.R.attr.progressBarStyleHorizontal);
        progress.setVisibility(View.GONE);
        root.addView(progress,new LinearLayout.LayoutParams(-1,-2));
        web=new WebView(this);
        root.addView(web,new LinearLayout.LayoutParams(-1,0,1));
        setContentView(root);
        WebSettings s=web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);
        s.setBuiltInZoomControls(true);
        since11(s,"setDisplayZoomControls",false);
        s.setUseWideViewPort(true);
        s.setLoadWithOverviewMode(true);
        s.setAllowFileAccess(false);
        since11(s,"setAllowContentAccess",false);
        s.setGeolocationEnabled(false);
        s.setSavePassword(false);
        s.setSaveFormData(false);
        s.setUserAgentString(AGENT);
        web.setWebViewClient(new Client());
        web.setWebChromeClient(new WebChromeClient(){
            public void onProgressChanged(WebView v,int n){
                if(progress.isIndeterminate())return;
                progress.setProgress(n);
                progress.setVisibility(n<100?View.VISIBLE:View.GONE);
            }
            public boolean onJsPrompt(WebView v,String url,String message,String value,JsPromptResult result){
                if(message==null || !message.startsWith(POST))return false;
                result.cancel();
                try {
                    org.json.JSONArray form=new org.json.JSONArray(message.substring(POST.length()));
                    URL page=new URL(url);
                    open(form.getString(0),form.getString(1),page.getProtocol()+"://"+page.getAuthority());
                } catch(Exception e){Toast.makeText(Browser.this,"Formular nicht unterstützt",Toast.LENGTH_SHORT).show();}
                return true;
            }
        });
        web.loadDataWithBaseURL(null,START,"text/html","UTF-8",null);
        web.requestFocus();
        onNewIntent(getIntent());
    }
    /** Methods newer than the API 10 compile library. Android 4.1 has all of them. */
    private static void since11(Object o,String name,Boolean value){
        try {
            if(value==null)o.getClass().getMethod(name).invoke(o);
            else o.getClass().getMethod(name,boolean.class).invoke(o,value);
        } catch(Exception e){throw new IllegalStateException(name,e);}
    }
    private void go(){
        if(address.getText().toString().trim().length()>0)open(target(address.getText().toString()));
    }
    protected void onNewIntent(Intent i){
        super.onNewIntent(i);
        if(Intent.ACTION_VIEW.equals(i.getAction()) && i.getData()!=null)open(target(i.getDataString()));
    }
    public void onBackPressed(){
        request++;
        progress.setIndeterminate(false);
        progress.setVisibility(View.GONE);
        if(web.canGoBack())web.goBack();else super.onBackPressed();
    }
    protected void onPause(){super.onPause();since11(web,"onPause",null);}
    protected void onResume(){super.onResume();since11(web,"onResume",null);}
    protected void onDestroy(){pool.shutdownNow();web.destroy();super.onDestroy();}
}
