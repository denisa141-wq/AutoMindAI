package com.automindai.avatar;

/** Pure lifecycle gate for the Filament frame loop. */
public final class AvatarLifecyclePolicy {
    private AvatarLifecyclePolicy() {
    }

    /**
     * Keep frames flowing during an active asynchronous model upload, or while
     * a ready model is selected for presentation. Never run while Activity is stopped.
     */
    public static boolean shouldRunFrameLoop(
            boolean lifecycleActive,
            boolean modelReady,
            boolean renderingEnabled
    ) {
        return lifecycleActive && (!modelReady || renderingEnabled);
    }
}
