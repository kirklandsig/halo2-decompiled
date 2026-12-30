// Play owns the Wi-Fi lock. online_host_android.c filters Wi-Fi and hotspot interfaces
// and checks each datagram's subnet. online_host.c chooses the game's addresses.
// This check is only for the hint to the player. Never make start, pause or stop wait for it.
package io.github.kirklandsig.halo2port;

import android.net.wifi.WifiManager;
import java.net.*;
import java.util.Enumeration;
import java.util.concurrent.Executor;
import java.util.function.Supplier;

final class SystemLink {
    final boolean enabled;
    private final Executor radio;
    private volatile boolean playing;
    private WifiManager.MulticastLock lock;    // Only the radio thread touches this.

    // Use a serial executor. The Wi-Fi service can take time to answer.
    SystemLink(boolean enabled, Executor radio) {
        this.enabled = enabled;
        this.radio = radio;
    }

    void start(Supplier<WifiManager> service) {
        if (!enabled || playing)
            return;
        playing = true;
        radio.execute(() -> acquire(service));
    }

    void pause() {
        if (!playing)
            return;
        playing = false;
        radio.execute(this::release);
    }

    // Some radios filter group traffic, including the game's broadcast searches.
    // A missing Wi-Fi service or a refused lock need not prevent unicast play.
    private void acquire(Supplier<WifiManager> service) {
        if (!playing || lock != null)
            return;
        try {
            WifiManager wifi = service.get();
            if (wifi == null || !playing)
                return;
            WifiManager.MulticastLock next = wifi.createMulticastLock("System Link");
            next.setReferenceCounted(false);
            next.acquire();
            lock = next;
        } catch (RuntimeException unavailable) {
            // Try again on the next resume.
        }
    }

    private void release() {
        if (lock == null)
            return;
        try {
            lock.release();
        } catch (RuntimeException unavailable) {
            // The service may have gone away. Ask for a fresh lock on resume.
        } finally {
            lock = null;
        }
    }

    // Android 12 deprecated getConnectionInfo. A station's connection or DHCP lease
    // would miss the phone's own hotspot anyway. Check the assigned addresses of both,
    // including a bridged hotspot. Keep the names in step with port_net_wifi_interface.
    static boolean usable(String name, InetAddress address, short prefix) {
        if (!(address instanceof Inet4Address) || prefix < 1 || prefix > 30)
            return false;
        int first = address.getAddress()[0] & 255;
        return first > 0 && first != 127 && first < 224 && name != null
                && name.matches("(wlan|swlan|wifi|ap|softap|br_ap)[0-9]*");
    }

    static boolean available() {
        try {
            Enumeration<NetworkInterface> all = NetworkInterface.getNetworkInterfaces();
            while (all != null && all.hasMoreElements()) {
                NetworkInterface card = all.nextElement();
                if (card.isUp() && !card.isLoopback() && !card.isPointToPoint())
                    for (InterfaceAddress ip : card.getInterfaceAddresses())
                        if (usable(card.getName(), ip.getAddress(), ip.getNetworkPrefixLength()))
                            return true;
            }
        } catch (SocketException | RuntimeException unavailable) {
            // Android 11 can also throw for a virtual interface whose parent disappeared.
        }
        return false;
    }
}
