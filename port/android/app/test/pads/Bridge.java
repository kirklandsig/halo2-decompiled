// Stand in for the native bridge. Keep the last state of each of the game's pads, and let the test say how hard the first
// one shakes, whether a film is showing and whether the player can look around.
package io.github.kirklandsig.halo2port;

class Bridge {
    static int[][] states = new int[4][];
    static int force;
    static boolean film, mayLook, twoWeapons;

    static void pad(int slot, int[] state) { states[slot] = state == null ? null : state.clone(); }
    static int rumble(int slot) { return slot == 0 ? force : 0; }
    static boolean film(boolean tap) { return film; }
    static boolean mayLook() { return mayLook; }
    static boolean twoWeapons() { return mayLook && !film && twoWeapons; }
}
