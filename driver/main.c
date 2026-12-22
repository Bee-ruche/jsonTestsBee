/* Reads JSON from standard input and prints its canonical form.
 *
 * The input may start with a line "#get <path>"; the JSON text is then what
 * follows that line, and only the value at the path is printed. A path is
 * names and array indices separated by dots ("a.0.b"); an empty path is the
 * whole value. A segment is a member name on an object and, on an array, a
 * decimal index without sign or leading zeros. A name that holds a dot or a
 * line break cannot be asked for. Error offsets count from the start of the
 * JSON text, after the "#get" line.
 *
 * Exit status: 0 done, 1 parse error or out of memory, 2 path not found,
 * 3 standard input or output failed.
 */
#include "json.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { EXIT_DONE, EXIT_BAD_INPUT, EXIT_NOT_FOUND, EXIT_IO };

static int report(json_error_code code, size_t offset)
{
    printf("error %s at %zu\n", json_error_name(code), offset);
    return EXIT_BAD_INPUT;
}

/* All of standard input in a new buffer, or NULL with *status set. */
static char *read_input(size_t *len, int *status)
{
    char *data = NULL;
    size_t cap = 0, got;

    *len = 0;
    do {
        if (*len == cap) {
            size_t new_cap = cap ? cap * 2 : 4096;
            char *moved = cap > SIZE_MAX / 2 ? NULL : realloc(data, new_cap);

            if (!moved) {
                free(data);
                *status = report(JSON_ERR_OUT_OF_MEMORY, *len);
                return NULL;
            }
            data = moved;
            cap = new_cap;
        }
        got = fread(data + *len, 1, cap - *len, stdin);
        *len += got;
    } while (got);
    if (ferror(stdin)) {
        free(data);
        fputs("cannot read standard input\n", stderr);
        *status = EXIT_IO;
        return NULL;
    }
    return data;
}

/* The element of an array named by a path segment, or NULL. */
static const json_value *element(const json_value *v,
                                 const char *segment, size_t len)
{
    size_t index = 0, i;

    if (!len || (len > 1 && segment[0] == '0'))
        return NULL;
    for (i = 0; i < len; i++) {
        size_t digit;

        if (segment[i] < '0' || segment[i] > '9')
            return NULL;
        digit = (size_t)(segment[i] - '0');
        if (index > (SIZE_MAX - digit) / 10)
            return NULL;
        index = index * 10 + digit;
    }
    return json_array_get(v, index);
}

static const json_value *follow(const json_value *v,
                                const char *path, size_t len)
{
    size_t start = 0;

    if (!len)
        return v;
    while (v) {
        const char *dot = memchr(path + start, '.', len - start);
        size_t n = dot ? (size_t)(dot - (path + start)) : len - start;
        const json_value *next = json_object_get(v, path + start, n);

        /* At most one of the two accessors applies to a given value. */
        v = next ? next : element(v, path + start, n);
        if (!dot)
            break;
        start += n + 1;
    }
    return v;
}

static int run(const char *input, size_t len)
{
    const char *path = NULL;
    size_t path_len = 0;
    json_error error;
    json_value *root;
    const json_value *wanted;
    char *text;
    size_t text_len;

    /* "#get" must be followed by a space or end its line. */
    if (len >= 4 && !memcmp(input, "#get", 4) &&
        (len == 4 || input[4] == ' ' || input[4] == '\n' ||
         (input[4] == '\r' && len > 5 && input[5] == '\n'))) {
        const char *end = memchr(input, '\n', len);
        size_t line = end ? (size_t)(end - input) : len;
        size_t skip = end ? line + 1 : len;

        if (input[line - 1] == '\r')     /* accept CR LF */
            line--;
        path = input + (line > 4 ? 5 : 4);
        path_len = line > 4 ? line - 5 : 0;
        input += skip;
        len -= skip;
    }

    root = json_parse(input, len, &error);
    if (!root)
        return report(error.code, error.offset);
    wanted = path ? follow(root, path, path_len) : root;
    if (!wanted) {
        puts("error not-found");
        json_free(root);
        return EXIT_NOT_FOUND;
    }
    text = json_write(wanted, &text_len);
    json_free(root);
    if (!text)
        return report(JSON_ERR_OUT_OF_MEMORY, len);
    fwrite(text, 1, text_len, stdout);
    putchar('\n');
    free(text);
    return EXIT_DONE;
}

int main(void)
{
    char *input;
    size_t len;
    int status = EXIT_DONE;

#ifdef _WIN32
    /* Keep the bytes as they are: no CR LF translation, no Ctrl-Z. */
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    input = read_input(&len, &status);
    if (!input)
        return status;
    status = run(input, len);
    free(input);
    if (fflush(stdout) || ferror(stdout)) {
        fputs("cannot write standard output\n", stderr);
        return EXIT_IO;
    }
    return status;
}
