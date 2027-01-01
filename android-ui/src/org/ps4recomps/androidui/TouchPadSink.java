// SPDX-License-Identifier: GPL-2.0-or-later
package org.ps4recomps.androidui;

/**
 * Callback interface bridging the shared PlayStation touch controller overlay
 * to a game runtime's libScePad input layer (via JNI, shared memory, or IPC).
 */
public interface TouchPadSink {
    int BTN_L3       = 0x000002;
    int BTN_R3       = 0x000004;
    int BTN_OPTIONS  = 0x000008;
    int BTN_UP       = 0x000010;
    int BTN_RIGHT    = 0x000020;
    int BTN_DOWN     = 0x000040;
    int BTN_LEFT     = 0x000080;
    int BTN_L2       = 0x000100;
    int BTN_R2       = 0x000200;
    int BTN_L1       = 0x000400;
    int BTN_R1       = 0x000800;
    int BTN_TRIANGLE = 0x001000;
    int BTN_CIRCLE   = 0x002000;
    int BTN_CROSS    = 0x004000;
    int BTN_SQUARE   = 0x008000;
    int BTN_TOUCHPAD = 0x100000;

    /**
     * Publishes the current virtual touch controller snapshot.
     *
     * @param buttonsMask  Orbis libScePad button bitmask.
     * @param leftX        Left stick X [0..255], 128 centered.
     * @param leftY        Left stick Y [0..255], 128 centered.
     * @param rightX       Right stick X [0..255], 128 centered.
     * @param rightY       Right stick Y [0..255], 128 centered.
     * @param leftActive   True while the virtual left stick is touched.
     * @param rightActive  True while virtual camera touch drag is active.
     * @param l2           Analog L2 trigger [0..255].
     * @param r2           Analog R2 trigger [0..255].
     */
    void onTouchPadState(int buttonsMask,
                         int leftX, int leftY,
                         int rightX, int rightY,
                         boolean leftActive, boolean rightActive,
                         int l2, int r2);
}
