// Let the controller test request a pulse without a phone.
// The full-strength request should reach Android at its maximum amplitude.
package android.os;

public class VibrationEffect {
    public static VibrationEffect createOneShot(long milliseconds, int amplitude) {
        assert milliseconds == 100 && amplitude == 255;
        return new VibrationEffect();
    }
}
