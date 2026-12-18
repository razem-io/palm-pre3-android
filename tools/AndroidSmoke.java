import android.util.Base64;
import android.net.Uri;
public class AndroidSmoke {
    public static void main(String[] args) throws Exception {
        Smoke.main(args);
        String label = "Pre 3 – Android";
        String uri = Uri.parse("content://pre3/test").buildUpon()
                        .appendQueryParameter("label", label).build().toString();
        String encoded = Base64.encodeToString(uri.getBytes("UTF-8"), Base64.NO_WRAP);
        Uri decoded = Uri.parse(new String(Base64.decode(encoded, Base64.NO_WRAP), "UTF-8"));
        if (!label.equals(decoded.getQueryParameter("label"))) throw new AssertionError();
        System.out.println("PRE3_FRAMEWORK_OK android.net.Uri android.util.Base64");
    }
}
