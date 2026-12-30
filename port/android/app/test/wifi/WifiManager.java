// Stand in for the phone's radio. Fail the test on an extra acquire or release.
package android.net.wifi;

public class WifiManager {
    public int created, acquired, released;
    public boolean held, refuses;

    public MulticastLock createMulticastLock(String tag) {
        assert !tag.isEmpty();
        created++;
        return new MulticastLock();
    }

    public class MulticastLock {
        private boolean counted = true;

        public void setReferenceCounted(boolean value) {
            counted = value;
        }

        public void acquire() {
            assert !counted && !held;
            if (refuses)
                throw new SecurityException();
            held = true;
            acquired++;
        }

        public void release() {
            assert held;
            held = false;
            released++;
        }
    }
}
