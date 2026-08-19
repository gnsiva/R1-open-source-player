#include "idle_shutdown.h"
#include "subprocess.h"

#include <stdio.h>
#include <stdlib.h>

/* The /sbin/poweroff call is target-only. It used to run unguarded on the
 * assumption that execvp() simply fails to find it on a dev machine -- that
 * is wrong on any systemd distro, where /sbin/poweroff is a symlink to
 * systemctl and logind grants an active local session the power-off right
 * without a password, so the simulator leaving its idle-shutdown or sleep
 * timer to expire would shut down the developer's own PC.
 *
 * The host branch is exit(0) rather than a no-op return: the simulator has
 * no emulated device power state to switch off, but from this process's own
 * point of view a real poweroff means "this process ends and never returns"
 * -- which exit(0) reproduces exactly. That keeps this function's does-not-
 * return contract true in BOTH builds (callers never get a return they have
 * to reason about differently per build), and makes the idle-shutdown/sleep
 * timers testable end to end on host: the window closing IS the timer
 * firing. */
void idle_shutdown_now(void) {
#ifndef HOST_BUILD
    char * argv[] = { "/sbin/poweroff", NULL };
    subprocess_run(argv, NULL, 0);
#else
    printf("idle_shutdown_now: poweroff on device -- exiting the simulator\n");
    exit(0);
#endif
}
