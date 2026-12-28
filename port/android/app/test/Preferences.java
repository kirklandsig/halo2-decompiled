// Android's saved preferences, kept in a map for the tests of the pages. The same object handles edits.
package io.github.kirklandsig.halo2port;

import android.content.SharedPreferences;
import java.lang.reflect.Proxy;
import java.util.Map;

final class Preferences {
    static SharedPreferences in(Map<String, Object> values) {
        Class<?>[] interfaces = {SharedPreferences.class, SharedPreferences.Editor.class};
        return (SharedPreferences)Proxy.newProxyInstance(Preferences.class.getClassLoader(), interfaces,
                (proxy, method, args) -> {
                    switch (method.getName()) {
                        case "contains": return values.containsKey(args[0]);
                        case "getInt":
                        case "getBoolean":
                        case "getString": return values.getOrDefault(args[0], args[1]);
                        case "edit": return proxy;
                        case "putInt":
                        case "putBoolean":
                        case "putString":
                            values.put((String)args[0], args[1]);
                            return proxy;
                        case "apply": return null;
                        default: throw new AssertionError(method);
                    }
                });
    }
}
