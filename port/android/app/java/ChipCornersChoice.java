// Only lighter shading uses this choice. Leave the phone's usual method alone when the box is clear.
package io.github.kirklandsig.halo2port;

final class ChipCornersChoice {
    boolean on;

    String words() {
        return on ? "chosen: finish triangles on the graphics chip" : "";
    }

    String[] settings() {
        return on ? new String[] {"HALO2_PORT_VULKAN_CORNERS", "chip"} : new String[0];
    }
}
