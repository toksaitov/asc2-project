// Tests the monitor's authorization to write the FPGA's memory
// (`devices.h`): `poke` reaches RAM above the window only after the debug
// port has read the CPU at rest with STOP held, and every way that lets the
// CPU go on, or resets the chip, takes it back.
//
// Those ways are in `bridge.c`, which needs the Pico SDK; the test reads it,
// named as its argument. A function, or a branch of the monitor's commands,
// that lowers STOP must call `bridge_monitor_resume` or `bridge_reset`.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "devices.h"

#define LOW_BYTES   0x2C000  // RAM below this is the bridge's, the FPGA's from here
#define RAM_BYTES   0x800000
#define LOW_ALONE   0x30000  // the bridge's RAM with no FPGA paired

static bridge_t bridge;
static unsigned failed_cnt;

// Checks that `poke` may write above the window when `is_free`, and not
// otherwise
static void expect_reach(bool is_free, const char *when)
{
    static const uint32_t above[] = { LOW_BYTES, LOW_BYTES + 4, 0x400000, RAM_BYTES - 4 };

    for (size_t i = 0; i < sizeof(above) / sizeof(above[0]); ++i) {
        if (bridge_monitor_may_poke(&bridge, above[i]) != is_free) {
            fprintf(stderr, "FAILED: monitor_test: poke was %s at 0x%08x %s\n", is_free ? "refused" : "let",
                    (unsigned) above[i], when);
            ++failed_cnt;
        }
    }
}

static void test_authorization(void)
{
    bridge.ram_size = RAM_BYTES;
    bridge.ram_low = LOW_BYTES;
    bridge_reset(&bridge);
    expect_reach(false, "after the reset");

    bridge_monitor_stopped(&bridge, true, 1, false);
    expect_reach(false, "while STOP is low");
    bridge_monitor_stopped(&bridge, false, 1, true);
    expect_reach(false, "after the reading of at_rest timed out");
    bridge_monitor_stopped(&bridge, true, 0, true);
    expect_reach(false, "after a reading that is not at rest");

    bridge_monitor_stopped(&bridge, true, 1, true);
    expect_reach(true, "after a reading at rest with STOP held");

    bridge_monitor_stopped(&bridge, false, 1, true);
    expect_reach(false, "after a later reading timed out");

    bridge_monitor_stopped(&bridge, true, 1, true);
    bridge_monitor_resume(&bridge);
    expect_reach(false, "after the CPU went on");

    bridge_monitor_stopped(&bridge, true, 1, true);
    bridge_reset(&bridge);
    expect_reach(false, "after a reset of the chip");

    // Unpaired, the bridge has all of RAM, and nothing lies above it
    bridge.ram_size = LOW_ALONE;
    bridge.ram_low = LOW_ALONE;
    bridge_reset(&bridge);
    bridge_monitor_stopped(&bridge, true, 1, true);
    if (bridge_monitor_may_poke(&bridge, LOW_ALONE)) {
        fprintf(stderr, "FAILED: monitor_test: poke was let past the RAM of an unpaired bridge\n");
        ++failed_cnt;
    }
}

/* The Ways to Let the CPU Go */

// The part of `bridge.c` that the scan is in: a function, or a branch of an
// `if` in one
typedef struct
{
    char func[64];
    unsigned stop_line; // first line that lowers STOP, or 0
    bool is_resumed;    // the part takes the authorization back
} part_t;

// Ends `part`: a part that lowers STOP must take the authorization back
static void part_end(const char *path, const part_t *part)
{
    if (part->stop_line != 0 && !part->is_resumed) {
        fprintf(stderr, "FAILED: monitor_test: %s lowers STOP on line %u, in %s, with no call of bridge_monitor_resume\n",
                path, part->stop_line, part->func);
        ++failed_cnt;
    }
}

// Reads `bridge.c` and checks each part that lowers STOP. `pins_init` and
// `chip_halt` lower it with the chip held in reset, where the CPU does not go.
static void test_resume_paths(const char *path)
{
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        perror("Failed to open bridge.c");
        exit(EXIT_FAILURE);
    }

    char line[512];
    unsigned line_no = 0;
    unsigned lowers = 0;
    part_t part = { "", 0, false };
    while (fgets(line, sizeof(line), file) != NULL) {
        ++line_no;
        bool is_func = strncmp(line, "static ", 7) == 0 && strchr(line, '(') != NULL && strchr(line, ';') == NULL;
        if (is_func || strstr(line, "} else") != NULL) {
            part_end(path, &part);
            part.stop_line = 0;
            part.is_resumed = false;
        }
        if (is_func) {
            // The function's name is the word before the first parenthesis
            const char *paren = strchr(line, '(');
            const char *name = paren;
            while (name > line && (name[-1] == '_' || (name[-1] >= 'a' && name[-1] <= 'z') || (name[-1] >= '0' && name[-1] <= '9'))) {
                --name;
            }
            snprintf(part.func, sizeof(part.func), "%.*s", (int) (paren - name), name);
        }
        if (strstr(line, "bridge_monitor_resume(") != NULL || strstr(line, "bridge_reset(") != NULL) {
            part.is_resumed = true;
        }
        bool is_lower = strstr(line, "gpio_put(PIN_STOP, false)") != NULL || strstr(line, "gpio_put(PIN_STOP, is_held)") != NULL;
        if (is_lower && strcmp(part.func, "pins_init") != 0 && strcmp(part.func, "chip_halt") != 0) {
            ++lowers;
            if (part.stop_line == 0) {
                part.stop_line = line_no;
            }
        }
    }
    part_end(path, &part);
    fclose(file);

    if (lowers == 0) {
        fprintf(stderr, "FAILED: monitor_test: %s lowers STOP nowhere\n", path);
        ++failed_cnt;
    }
    printf("monitor_test: %u places in bridge.c lower STOP\n", lowers);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: monitor_test BRIDGE_C\n");
        return EXIT_FAILURE;
    }

    test_authorization();
    test_resume_paths(argv[1]);

    if (failed_cnt != 0) {
        return EXIT_FAILURE;
    }
    printf("monitor_test: poke reaches the FPGA's memory only after a reading at rest with STOP held, and every way that lets the CPU go takes that back\n");

    return EXIT_SUCCESS;
}
