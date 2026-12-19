package local.rib.browser;
/** Host JVM check of the address bar rules. */
final class TargetTest {
    public static void main(String[] a){
        String search="https://www.bing.com/search?q=";
        String[][] t={{"heise.de","https://heise.de"},{" www.heise.de/news ","https://www.heise.de/news"},
            {"HTTP://example.com","HTTP://example.com"},{"https://a.de/x?y=1","https://a.de/x?y=1"},
            {"10.0.0.1:8080/a","https://10.0.0.1:8080/a"},{"palm pre",search+"palm+pre"},
            {"wetter",search+"wetter"},{"was ist heise.de",search+"was+ist+heise.de"},{"größe",search+"gr%C3%B6%C3%9Fe"},
            {"a.de?q=1","https://a.de?q=1"}};
        for(String[] x:t)if(!Browser.target(x[0]).equals(x[1]))throw new AssertionError(x[0]+" -> "+Browser.target(x[0]));
        System.out.println("ADDRESS_TEST_OK");
    }
}
