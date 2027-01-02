// With System Link enabled, start queues a request for the Wi-Fi multicast lock and pause queues its release.
// Play calls available separately to decide whether to show a hint about Wi-Fi or a hotspot.
// Never delay start, pause or stop for that check.
// online_host_android.c checks each datagram's subnet. online_host.c chooses the game's addresses.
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

    // Try to take the lock if the game is playing when the radio thread checks.
    // Without the lock some radios filter out the game's broadcast searches.
    // Direct messages between players can still work without the lock.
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

    // Return true for a Wi-Fi or hotspot IPv4 address usable for System Link searches.
    // Prefixes of 31 or 32 bits leave no broadcast address. Exclude first bytes of 0,
    // 127 (loopback) and 224 or higher (multicast groups and reserved addresses).
    // Checking only the phone's Wi-Fi connection would miss its own hotspot.
    // Keep the interface names in step with port_net_wifi_interface.
    static boolean usable(String name, InetAddress address, short prefix) {
        if (name == null || !(address instanceof Inet4Address) || prefix < 1 || prefix > 30)
            return false;
        final String bridge = "ap_br_";
        if (name.startsWith(bridge))
            name = name.substring(bridge.length());
        int first = address.getAddress()[0] & 255;
        return first > 0 && first != 127 && first < 224 && name.matches("(wlan|swlan|wifi|ap|softap|br_ap)[0-9]*");
    }

    // Return true if an interface to a network, one that is up, has a usable address: not the phone's own loopback and no
    // connection to a single other end. A failed lookup returns false.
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
