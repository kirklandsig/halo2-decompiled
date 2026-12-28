// List a chosen number of controllers, numbered from 0 on, except those that the test calls gone.
// Changing either simulates devices added or removed. The test tells the listener itself.
package android.hardware.input;

import android.view.InputDevice;
import java.util.HashSet;
import java.util.Set;
import java.util.stream.IntStream;

public class InputManager {
    public interface InputDeviceListener {}
    public int count;
    public final Set<Integer> gone = new HashSet<>();
    public void registerInputDeviceListener(InputDeviceListener listener, Object handler) {}
    public void unregisterInputDeviceListener(InputDeviceListener listener) {}
    public int[] getInputDeviceIds() { return IntStream.range(0, count).filter(id -> !gone.contains(id)).toArray(); }
    public InputDevice getInputDevice(int id) { return id < count && !gone.contains(id) ? new InputDevice(id) : null; }
}
