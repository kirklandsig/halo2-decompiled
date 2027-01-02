// Test when System Link holds the Wi-Fi lock and which addresses it accepts.
// A stand-in radio and made-up addresses let the test run without Android or a network.
package io.github.kirklandsig.halo2port;

import android.net.wifi.WifiManager;
import java.net.InetAddress;
import java.util.ArrayDeque;

public class SystemLinkTest {
    private static void lock() {
        WifiManager wifi = new WifiManager();
        SystemLink off = new SystemLink(false, Runnable::run);
        off.start(() -> { throw new AssertionError(); });
        off.pause();
        // A pause before the radio thread gets its turn must cancel a pending acquire.
        ArrayDeque<Runnable> queue = new ArrayDeque<>();
        SystemLink waiting = new SystemLink(true, queue::add);
        waiting.start(() -> wifi);
        waiting.pause();
        queue.forEach(Runnable::run);
        assert wifi.created == 0;
        SystemLink link = new SystemLink(true, Runnable::run);
        link.start(() -> null);
        link.pause();
        wifi.refuses = true;
        link.start(() -> wifi);
        link.pause();
        assert wifi.created == 1 && !wifi.held;
        wifi.refuses = false;
        for (int run = 1; run <= 3; run++) {
            link.start(() -> wifi);
            link.start(() -> wifi);
            assert wifi.held && wifi.acquired == run;
            link.pause();
            link.pause();
            assert !wifi.held && wifi.released == run;
        }
    }

    private static void addresses() throws Exception {
        InetAddress phone = InetAddress.getByAddress(new byte[]{(byte)192, 0, 2, 7});
        for (String name : new String[]{"wlan0", "wlan1", "swlan0", "wifi0", "ap0", "softap0", "br_ap0",
                "ap_br_wlan2", "ap_br_ap0"}) {
            assert SystemLink.usable(name, phone, (short)26);
            for (short prefix : new short[]{-1, 0, 31, 32})
                assert !SystemLink.usable(name, phone, prefix);
        }
        for (String name : new String[]{null, "lo", "tun0", "rmnet_data0", "eth0", "apn0", "wlan0-p2p",
                "ap_br_", "ap_br_tun0", "ap_br_wlan2-p2p", "ap_br_ap_br_wlan1"})
            assert !SystemLink.usable(name, phone, (short)24);
        for (byte[] ip : new byte[][]{new byte[16], new byte[4], {127, 0, 0, 1}, {(byte)224, 1, 2, 3}})
            assert !SystemLink.usable("wlan0", InetAddress.getByAddress(ip), (short)24);
    }

    public static void main(String[] args) throws Exception {
        lock();
        addresses();
        System.out.println("PASS Wi-Fi lock off, refused, resumed and released, Wi-Fi and hotspot addresses");
    }
}
