#include <inttypes.h>
#include <stdio.h>
#include <sys/mman.h>

/* Cat Loader hooks addresses in Unity and IL2CPP after they are loaded.
 * ShadowHook's linker monitor is for deferred hooks and unload callbacks.
 * Address hooks need neither the private Android linker entry points nor
 * the probe library loaded by that monitor. */
int __wrap_sh_linker_init(void) { return 0; }
int __wrap_sh_task_init(void) { return 0; }

static void *map_at_hint(uintptr_t hint, size_t size) {
    return mmap((void *)hint, size, PROT_READ | PROT_WRITE | PROT_EXEC,
                MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
}

static void *try_map_in_range(uintptr_t hint, size_t size, uintptr_t low, uintptr_t high) {
    void *page = map_at_hint(hint, size);
    if (page == MAP_FAILED || ((uintptr_t)page >= low && (uintptr_t)page <= high)) return page;
    munmap(page, size);
    return MAP_FAILED;
}

void *ml_arm_map_trampoline(size_t size, uintptr_t low, uintptr_t high) {
    if (low == 0 && high == 0) return map_at_hint(0, size);

    const uint64_t align = size - 1;
    uint64_t first = ((uint64_t)low + align) & ~align;
    if (first > high) return MAP_FAILED;
    void *page = try_map_in_range((uintptr_t)first, size, low, high);
    if (page != MAP_FAILED) return page;

    /* A large IL2CPP mapping can occupy the initial mmap hint while leaving
     * usable gaps elsewhere in Thumb branch range. Hints never replace a mapping. */
    FILE *maps = fopen("/proc/self/maps", "r");
    if (!maps) return MAP_FAILED;
    char line[512];
    while (first <= high && fgets(line, sizeof line, maps)) {
        uint64_t start, end;
        if (sscanf(line, "%" SCNx64 "-%" SCNx64, &start, &end) != 2 || end <= first) continue;
        if (first + size <= start) {
            page = try_map_in_range((uintptr_t)first, size, low, high);
            if (page != MAP_FAILED) break;
        }
        first = (end + align) & ~align;
    }
    if (page == MAP_FAILED && feof(maps) && first <= high)
        page = try_map_in_range((uintptr_t)first, size, low, high);
    fclose(maps);
    return page;
}
