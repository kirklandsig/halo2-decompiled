// Exercise the settings page's saved choices on a host with the Android SDK.
package io.github.kirklandsig.halo2port;

import android.content.SharedPreferences;
import java.lang.reflect.Proxy;
import java.util.*;

public class SettingsPageTest {
    // The page uses only integer and Boolean preferences. Let the same object handle edits.
    private static SharedPreferences preferences(Map<String, Object> values) {
        Class<?>[] interfaces = {SharedPreferences.class, SharedPreferences.Editor.class};
        return (SharedPreferences)Proxy.newProxyInstance(SettingsPageTest.class.getClassLoader(), interfaces,
                (proxy, method, args) -> {
                    switch (method.getName()) {
                        case "contains": return values.containsKey(args[0]);
                        case "getInt":
                        case "getBoolean": return values.getOrDefault(args[0], args[1]);
                        case "edit": return proxy;
                        case "putInt":
                        case "putBoolean":
                            values.put((String)args[0], args[1]);
                            return proxy;
                        case "apply": return null;
                        default: throw new AssertionError(method);
                    }
                });
    }

    public static void main(String[] args) {
        Map<String, Object> values = new HashMap<>();
        SettingsPage page = new SettingsPage(null, preferences(values));
        assert page.forGame().length == 0;
        TiltChoice choice = new TiltChoice();
        choice.mode = 2;
        choice.speed = 25;
        choice.invertVertical = true;
        page.keep(choice);
        assert values.equals(Map.of("tilt", 2, "tilt-speed", 25,
                "tilt-invert-horizontal", false, "tilt-invert-vertical", true));
        SettingsPage reopened = new SettingsPage(null, preferences(values));
        assert Arrays.equals(reopened.forGame(), choice.settings());
        assert reopened.forReport().equals(choice.words());
    }
}
