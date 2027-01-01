#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef int32_t (*Script)(const uint8_t *, size_t, float *, size_t, const uint8_t *, size_t, uint8_t *, size_t);
typedef const char *(*Message)(void);

static Script script;
static Message trap_message;

int32_t skull_script_load(const uint8_t *path, size_t len) {
    wchar_t wide[1024], full[1024];
    int n = MultiByteToWideChar(CP_UTF8, 0, (const char *)path, (int)len, wide, 1023);
    if (n <= 0) return 0;
    wide[n] = 0;
    if (!GetFullPathNameW(wide, 1024, full, NULL)) return 0;
    HMODULE library = LoadLibraryW(full);
    if (!library) return 0;
    Script found = (Script)(void *)GetProcAddress(library, "skull_script");
    if (!found) return 0;
    /* Earlier libraries stay loaded: the runtime inside may still hold on to this thread. */
    script = found;
    trap_message = (Message)(void *)GetProcAddress(library, "blood_last_trap_msg");
    return 1;
}

int32_t skull_script_invoke(const uint8_t *name, size_t name_len, float *data, size_t data_len, const uint8_t *heard, size_t heard_len, uint8_t *said, size_t said_len) {
    if (!script) return -1;
    return script(name, name_len, data, data_len, heard, heard_len, said, said_len);
}

int32_t skull_script_trap(uint8_t *out, size_t len) {
    const char *message = trap_message ? trap_message() : NULL;
    if (!message) return 0;
    size_t n = strlen(message);
    if (n > len) n = len;
    memcpy(out, message, n);
    return (int32_t)n;
}
