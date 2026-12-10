/* md_keyheld.c: is a button held down right now? For the Music Director system's safe mode: holding Select while
 * switching on skips the Music Director and opens the usual menu (with its USB file link and network modes).
 *
 *   md-keyheld [select|start|a|b|x|y|l1|r1]     exits 0 if held, 1 if not (2 if no input device could be read)
 *
 * The RG280V's buttons are keyboard keys to Linux (OpenDingux's mapping, as in app/main.c). */
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    static const struct { const char *n; int code; } K[] = {
        { "select", KEY_ESC }, { "start", KEY_ENTER }, { "a", KEY_LEFTCTRL }, { "b", KEY_LEFTALT },
        { "x", KEY_SPACE }, { "y", KEY_LEFTSHIFT }, { "l1", KEY_TAB }, { "r1", KEY_BACKSPACE },
    };
    const char *want = argc > 1 ? argv[1] : "select";
    int code = -1, i, read_any = 0;
    for (i = 0; i < (int)(sizeof K / sizeof K[0]); i++) if (!strcmp(K[i].n, want)) code = K[i].code;
    if (code < 0) { fprintf(stderr, "md-keyheld: no button called %s\n", want); return 2; }
    for (i = 0; i < 32; i++) {
        char path[64];
        unsigned char bits[KEY_MAX / 8 + 1];
        int fd;
        snprintf(path, sizeof path, "/dev/input/event%d", i);
        if ((fd = open(path, O_RDONLY)) < 0) continue;
        memset(bits, 0, sizeof bits);
        if (ioctl(fd, EVIOCGKEY(sizeof bits), bits) >= 0) {
            read_any = 1;
            if (bits[code / 8] & (1 << (code % 8))) { close(fd); return 0; }
        }
        close(fd);
    }
    return read_any ? 1 : 2;
}
