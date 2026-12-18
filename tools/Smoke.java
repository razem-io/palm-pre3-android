public class Smoke {
    public static void main(String[] args) {
        int n = 0;
        for (int i = 0; i < 1000; i++) n += i;
        if (n != 499500) throw new AssertionError();
        System.out.println("PRE3_GUEST_OK " + System.getProperty("java.vm.name"));
        System.out.println("PRE3_KERNEL " + System.getProperty("os.version"));
        System.out.println("PRE3_ARCH " + System.getProperty("os.arch"));
    }
}
