#include "firmware_update.h"
#include "input_device_utils.h"
#include "subprocess.h"

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef HOST_BUILD
  #define FIRMWARE_UPDATE_SD_ROOT "./music"
#else
  #define FIRMWARE_UPDATE_SD_ROOT "/data/mnt/sd_0"
#endif

static bool is_upt_file(const char * name) {
    const char * ext = strrchr(name, '.');
    return ext && strcasecmp(ext, ".upt") == 0;
}

bool firmware_update_scan(char * out_path, size_t out_size) {
    DIR * dir = opendir(FIRMWARE_UPDATE_SD_ROOT);
    if (!dir) return false;

    bool found = false;
    struct dirent * de;
    while ((de = readdir(dir)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (!is_upt_file(de->d_name)) continue;

        char full_path[512];
        snprintf(full_path, sizeof(full_path), "%s/%s", FIRMWARE_UPDATE_SD_ROOT, de->d_name);

        struct stat st;
        if (stat(full_path, &st) != 0 || !S_ISREG(st.st_mode)) continue;

        snprintf(out_path, out_size, "%s", full_path);
        found = true;
        break;
    }
    closedir(dir);
    return found;
}

void firmware_update_enter_recovery(void) {
    /* Target-only, for the /sbin/reboot below: on a systemd dev machine
     * that path is a systemctl symlink logind will honour for an active
     * local session without a password, so the simulator's own Firmware
     * Update screen would reboot the developer's PC (see
     * idle_shutdown_now()'s own comment). /usr/bin/bootmode.sh is
     * device-only and did already fail on host, which left the reboot as
     * the one half of this that really fired -- the worst possible split.
     *
     * Host exits instead, same reasoning as idle_shutdown_now(): no *.upt
     * is flashed and nothing reboots into recovery (there is no recovery
     * partition here), but the process ending is what this function's
     * does-not-return contract means from the caller's side, and it's an
     * honest signal that on a real device the app would be gone at this
     * point rather than returning to the Firmware Update screen. */
#ifndef HOST_BUILD
    char * bootmode_argv[] = { "/usr/bin/bootmode.sh", "Recovery", NULL };
    subprocess_run(bootmode_argv, NULL, 0);

    char * reboot_argv[] = { "/sbin/reboot", NULL };
    subprocess_run(reboot_argv, NULL, 0);
#else
    printf("firmware_update_enter_recovery: recovery boot is device-only -- exiting the simulator\n");
    exit(0);
#endif
}

#define KEY_BITS_PER_LONG (sizeof(unsigned long) * 8)
#define KEY_BITS_ARRAY_LEN ((KEY_MAX / KEY_BITS_PER_LONG) + 1)

static bool device_reports_key_down(const char * path, int keycode) {
    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return false;

    unsigned long keys[KEY_BITS_ARRAY_LEN];
    memset(keys, 0, sizeof(keys));
    bool down = false;
    if (ioctl(fd, EVIOCGKEY(sizeof(keys)), keys) >= 0) {
        down = (keys[keycode / KEY_BITS_PER_LONG] >> (keycode % KEY_BITS_PER_LONG)) & 1UL;
    }
    close(fd);
    return down;
}

void firmware_update_check_boot_combo(void) {
    char gpio_keys_path[64];
    char adc_keyboard_path[64];
    /* Power lives on "md-gpio-keys", Volume Up lives on "jz adc keyboard" --
     * same device split hw_buttons.c found and documented (see its own
     * comment on why the two live on separate evdev nodes on this board). */
    if (!find_input_device_by_name("md-gpio-keys", gpio_keys_path, sizeof(gpio_keys_path))) return;
    if (!find_input_device_by_name("jz adc keyboard", adc_keyboard_path, sizeof(adc_keyboard_path))) return;

    if (!device_reports_key_down(gpio_keys_path, KEY_POWER)) return;
    if (!device_reports_key_down(adc_keyboard_path, KEY_VOLUMEUP)) return;

    char upt_path[512];
    if (!firmware_update_scan(upt_path, sizeof(upt_path))) return;

    fprintf(stderr, "firmware_update: boot combo held and %s found, entering recovery\n", upt_path);
    firmware_update_enter_recovery();
}
