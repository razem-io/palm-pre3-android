package local.rib.browser;
import java.io.IOException;
import java.net.*;
import java.util.*;
import javax.net.ssl.*;

/** Android 4.1 supports TLS 1.2 but leaves it off. Certificate and host checks stay at their defaults. */
final class Tls extends SSLSocketFactory {
    private static final String[] CIPHERS={
        "TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA","TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA",
        "TLS_ECDHE_ECDSA_WITH_AES_256_CBC_SHA","TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA",
        "TLS_RSA_WITH_AES_128_CBC_SHA","TLS_RSA_WITH_AES_256_CBC_SHA"};
    private final SSLSocketFactory base;
    Tls() throws java.security.GeneralSecurityException {
        SSLContext c=SSLContext.getInstance("TLS");
        c.init(null,null,null);
        base=c.getSocketFactory();
    }
    private static String[] keep(String[] wanted,String[] supported){
        List<String> out=new ArrayList<String>(Arrays.asList(wanted));
        out.retainAll(Arrays.asList(supported));
        return out.toArray(new String[out.size()]);
    }
    private static Socket tune(Socket s){
        SSLSocket t=(SSLSocket)s;
        t.setEnabledProtocols(keep(new String[]{"TLSv1","TLSv1.1","TLSv1.2"},t.getSupportedProtocols()));
        t.setEnabledCipherSuites(keep(CIPHERS,t.getSupportedCipherSuites()));
        return t;
    }
    public String[] getDefaultCipherSuites(){return keep(CIPHERS,base.getSupportedCipherSuites());}
    public String[] getSupportedCipherSuites(){return base.getSupportedCipherSuites();}
    public Socket createSocket() throws IOException {return tune(base.createSocket());}
    public Socket createSocket(Socket s,String h,int p,boolean close) throws IOException {return tune(base.createSocket(s,h,p,close));}
    public Socket createSocket(String h,int p) throws IOException {return tune(base.createSocket(h,p));}
    public Socket createSocket(String h,int p,InetAddress l,int lp) throws IOException {return tune(base.createSocket(h,p,l,lp));}
    public Socket createSocket(InetAddress h,int p) throws IOException {return tune(base.createSocket(h,p));}
    public Socket createSocket(InetAddress h,int p,InetAddress l,int lp) throws IOException {return tune(base.createSocket(h,p,l,lp));}
}
