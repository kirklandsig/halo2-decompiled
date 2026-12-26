// List a chosen number of controllers for the pause test.
// Changing the count simulates devices added or removed while the game is away.
package android.hardware.input;

import android.view.InputDevice;

public class InputManager {
    public interface InputDeviceListener {}
    public int count;
    public void registerInputDeviceListener(InputDeviceListener listener, Object handler) {}
    public void unregisterInputDeviceListener(InputDeviceListener listener) {}
    public int[] getInputDeviceIds() {
        int[] ids = new int[count];
        for (int i = 0; i < count; i++)
            ids[i] = i;
        return ids;
    }
    public InputDevice getInputDevice(int id) { return id < count ? new InputDevice(id) : null; }
}
