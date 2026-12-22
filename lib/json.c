#include "json.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* JSON_NULL is zero on purpose: a zeroed json_value is a valid null. */
typedef enum {
    JSON_NULL, JSON_FALSE, JSON_TRUE, JSON_NUMBER,
    JSON_STRING, JSON_ARRAY, JSON_OBJECT
} json_type;

/* A growing run of bytes: a decoded string, a number's text or the output. */
typedef struct { char *data; size_t len, cap; } buffer;

typedef struct json_member json_member;
struct json_value {
    json_type type;
    union {
        buffer text;             /* numbers and strings */
        struct {                 /* arrays and objects */
            json_member *items;
            size_t count, cap;
        } list;
    } u;
};

/* One entry of an array or object. In an array the name stays empty. */
struct json_member { buffer name; json_value value; };

typedef struct {
    const unsigned char *data;
    size_t len, pos;
    int depth;
    json_error *error;
} parser;

/* The two-character escapes: the letter after the backslash and its byte. */
static const char escape_letters[] = "\"\\bfnrt/";
static const char escape_bytes[] = "\"\\\b\f\n\r\t/";

/* Returns items, moved if necessary so that it holds at least need elements of
 * the given size, and updates *cap. On failure returns NULL and leaves items
 * and *cap as they were. */
static void *reserve(void *items, size_t *cap, size_t need, size_t size)
{
    size_t new_cap = *cap ? *cap : 8;
    void *moved;
    if (need <= *cap)
        return items;
    while (new_cap < need) {
        if (new_cap > SIZE_MAX / 2)
            return NULL;
        new_cap *= 2;
    }
    if (new_cap > SIZE_MAX / size)
        return NULL;
    moved = realloc(items, new_cap * size);
    if (moved)
        *cap = new_cap;
    return moved;
}

/* Appends n bytes and keeps a NUL after them. Returns 0 if out of memory. */
static int append(buffer *b, const void *bytes, size_t n)
{
    char *data;
    if (n >= SIZE_MAX - b->len)
        return 0;
    data = reserve(b->data, &b->cap, b->len + n + 1, 1);
    if (!data)
        return 0;
    b->data = data;
    if (n)
        memcpy(data + b->len, bytes, n);
    b->len += n;
    data[b->len] = '\0';
    return 1;
}

/* Releases what a value owns, but not the value itself. The recursion is no
 * deeper than the parser allowed. */
static void release(json_value *v)
{
    size_t i;
    if (v->type == JSON_NUMBER || v->type == JSON_STRING) {
        free(v->u.text.data);
    } else if (v->type == JSON_ARRAY || v->type == JSON_OBJECT) {
        for (i = 0; i < v->u.list.count; i++) {
            free(v->u.list.items[i].name.data);
            release(&v->u.list.items[i].value);
        }
        free(v->u.list.items);
    }
}

void json_free(json_value *value)
{
    if (value)
        release(value);
    free(value);
}

/* Every parse function returns 1 on success and 0 once an error is recorded. */
static int fail(parser *p, json_error_code code, size_t offset)
{
    p->error->code = code;
    p->error->offset = offset;
    return 0;
}

/* The current position does not hold what the grammar needs. */
static int fail_here(parser *p, json_error_code code)
{
    if (p->pos >= p->len)
        return fail(p, JSON_ERR_UNEXPECTED_END, p->len);
    return fail(p, code, p->pos);
}

/* The current byte, or -1 at the end. */
static int peek(const parser *p) { return p->pos < p->len ? p->data[p->pos] : -1; }
static int is_digit(int c) { return c >= '0' && c <= '9'; }

/* Steps over the current byte if it is c. */
static int take(parser *p, int c)
{
    if (peek(p) != c)
        return 0;
    p->pos++;
    return 1;
}

static void skip_space(parser *p)
{
    int c;
    while ((c = peek(p)) == ' ' || c == '\t' || c == '\n' || c == '\r')
        p->pos++;
}

static int parse_literal(parser *p, json_value *out, json_type t, const char *s)
{
    for (; *s; s++, p->pos++)
        if (peek(p) != *s)
            return fail_here(p, JSON_ERR_BAD_LITERAL);
    out->type = t;
    return 1;
}

static int parse_digits(parser *p)
{
    if (!is_digit(peek(p)))
        return fail_here(p, JSON_ERR_BAD_NUMBER);
    while (is_digit(peek(p)))
        p->pos++;
    return 1;
}

static int parse_number(parser *p, json_value *out)
{
    size_t start = p->pos;
    take(p, '-');
    if (take(p, '0')) {
        if (is_digit(peek(p)))       /* no leading zeros */
            return fail(p, JSON_ERR_BAD_NUMBER, p->pos);
    } else if (!parse_digits(p)) {
        return 0;
    }
    if (take(p, '.') && !parse_digits(p))
        return 0;
    if (take(p, 'e') || take(p, 'E')) {
        if (!take(p, '+'))
            take(p, '-');
        if (!parse_digits(p))
            return 0;
    }
    out->type = JSON_NUMBER;         /* u.text is still all zero */
    if (!append(&out->u.text, p->data + start, p->pos - start))
        return fail(p, JSON_ERR_OUT_OF_MEMORY, start);
    return 1;
}

/* The length of the well-formed UTF-8 sequence starting at s, of which avail
 * bytes exist, or 0. Only for lead bytes of 0x80 and above. */
static size_t utf8_length(const unsigned char *s, size_t avail)
{
    /* The second byte has a narrower range after some lead bytes, which rules
     * out overlong forms, surrogates and code points past U+10FFFF. */
    int low = s[0] == 0xE0 ? 0xA0 : s[0] == 0xF0 ? 0x90 : 0x80;
    int high = s[0] == 0xED ? 0x9F : s[0] == 0xF4 ? 0x8F : 0xBF;
    size_t n, i;
    if (s[0] < 0xC2 || s[0] > 0xF4)
        return 0;
    n = s[0] < 0xE0 ? 2 : s[0] < 0xF0 ? 3 : 4;
    if (n > avail || s[1] < low || s[1] > high)
        return 0;
    for (i = 2; i < n; i++)
        if (s[i] < 0x80 || s[i] > 0xBF)
            return 0;
    return n;
}

/* Reads the four hex digits of the \u escape whose backslash is at escape. */
static int parse_hex4(parser *p, size_t escape, unsigned long *code)
{
    static const char hex[] = "0123456789abcdefABCDEF";
    int i;
    *code = 0;
    for (i = 0; i < 4; i++, p->pos++) {
        int c = peek(p);
        /* strchr would also find the terminator, hence the test for NUL. */
        const char *found = c > 0 ? strchr(hex, c) : NULL;
        size_t digit;
        if (c < 0)
            return fail(p, JSON_ERR_UNEXPECTED_END, p->len);
        if (!found)
            return fail(p, JSON_ERR_BAD_ESCAPE, escape);
        digit = (size_t)(found - hex);
        *code = *code * 16 + (digit < 16 ? digit : digit - 6);
    }
    return 1;
}

/* Reads what follows "\u", joining a surrogate pair into one code point. */
static int parse_code_point(parser *p, size_t escape, unsigned long *code)
{
    unsigned long low;
    size_t second;
    int i;
    if (!parse_hex4(p, escape, code))
        return 0;
    if (*code >= 0xDC00 && *code <= 0xDFFF)
        return fail(p, JSON_ERR_BAD_SURROGATE, escape);
    if (*code < 0xD800 || *code > 0xDBFF)
        return 1;
    /* A high surrogate: a \u escape holding a low one must follow. */
    second = p->pos;
    for (i = 0; i < 2; i++, p->pos++) {
        if (peek(p) < 0)
            return fail(p, JSON_ERR_UNEXPECTED_END, p->len);
        if (peek(p) != "\\u"[i])
            return fail(p, JSON_ERR_BAD_SURROGATE, escape);
    }
    if (!parse_hex4(p, second, &low))
        return 0;
    if (low < 0xDC00 || low > 0xDFFF)
        return fail(p, JSON_ERR_BAD_SURROGATE, escape);
    *code = 0x10000 + ((*code - 0xD800) << 10) + (low - 0xDC00);
    return 1;
}

static int append_utf8(buffer *b, unsigned long code)
{
    static const unsigned char lead[] = {0, 0, 0xC0, 0xE0, 0xF0};
    size_t n = code < 0x80 ? 1 : code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
    unsigned char s[4];
    size_t i;
    /* The continuation bytes, six bits each, from the last one back. */
    for (i = n - 1; i > 0; i--, code >>= 6)
        s[i] = (unsigned char)(0x80 | (code & 0x3F));
    s[0] = (unsigned char)(lead[n] | code);
    return append(b, s, n);
}

/* Decodes one escape; the current byte is its backslash. */
static int parse_escape(parser *p, buffer *out)
{
    size_t escape = p->pos++;
    unsigned long code;
    int c = peek(p);
    if (c < 0)
        return fail(p, JSON_ERR_UNEXPECTED_END, p->len);
    p->pos++;
    if (c == 'u') {
        if (!parse_code_point(p, escape, &code))
            return 0;
    } else {
        const char *found = c ? strchr(escape_letters, c) : NULL;
        if (!found)
            return fail(p, JSON_ERR_BAD_ESCAPE, escape);
        code = (unsigned char)escape_bytes[found - escape_letters];
    }
    if (!append_utf8(out, code))
        return fail(p, JSON_ERR_OUT_OF_MEMORY, escape);
    return 1;
}

/* The current byte is the opening quote. out must be all zero; on success it
 * holds the decoded bytes, and even an empty string has a buffer. */
static int parse_string(parser *p, buffer *out)
{
    if (!append(out, NULL, 0))
        return fail(p, JSON_ERR_OUT_OF_MEMORY, p->pos);
    p->pos++;
    for (;;) {
        int c = peek(p);
        size_t n = 1;
        if (c < 0)
            return fail(p, JSON_ERR_UNEXPECTED_END, p->len);
        if (c == '"')
            break;
        if (c == '\\') {
            if (!parse_escape(p, out))
                return 0;
            continue;
        }
        if (c < 0x20)
            return fail(p, JSON_ERR_CONTROL_CHARACTER, p->pos);
        if (c >= 0x80) {
            n = utf8_length(p->data + p->pos, p->len - p->pos);
            if (!n)
                return fail(p, JSON_ERR_BAD_UTF8, p->pos);
        }
        if (!append(out, p->data + p->pos, n))
            return fail(p, JSON_ERR_OUT_OF_MEMORY, p->pos);
        p->pos += n;
    }
    p->pos++;
    return 1;
}

static int parse_value(parser *p, json_value *out);

/* One element of an array, or one "name": value of an object. It is counted
 * before it is parsed, so that whatever it comes to own is released with the
 * rest of the tree if parsing fails. */
static int parse_entry(parser *p, json_value *out)
{
    json_member *m = reserve(out->u.list.items, &out->u.list.cap,
                             out->u.list.count + 1, sizeof *m);
    if (!m)
        return fail(p, JSON_ERR_OUT_OF_MEMORY, p->pos);
    out->u.list.items = m;
    m += out->u.list.count++;
    memset(m, 0, sizeof *m);
    if (out->type == JSON_OBJECT) {
        skip_space(p);
        if (peek(p) != '"')
            return fail_here(p, JSON_ERR_UNEXPECTED_BYTE);
        if (!parse_string(p, &m->name))
            return 0;
        skip_space(p);
        if (!take(p, ':'))
            return fail_here(p, JSON_ERR_UNEXPECTED_BYTE);
    }
    return parse_value(p, &m->value);
}

/* Arrays and objects: the current byte is the opening bracket. */
static int parse_container(parser *p, json_value *out, json_type type)
{
    int close = type == JSON_ARRAY ? ']' : '}';
    if (p->depth == JSON_MAX_DEPTH)
        return fail(p, JSON_ERR_TOO_DEEP, p->pos);
    p->depth++;
    p->pos++;
    out->type = type;                /* the union is still all zero */
    skip_space(p);
    while (!take(p, close)) {
        if (out->u.list.count && !take(p, ','))
            return fail_here(p, JSON_ERR_UNEXPECTED_BYTE);
        if (!parse_entry(p, out))
            return 0;
        skip_space(p);
    }
    p->depth--;
    return 1;
}

/* out must be all zero. On failure it is still safe to release. */
static int parse_value(parser *p, json_value *out)
{
    int c;
    skip_space(p);
    switch (c = peek(p)) {
    case '[': return parse_container(p, out, JSON_ARRAY);
    case '{': return parse_container(p, out, JSON_OBJECT);
    case '"':
        out->type = JSON_STRING;
        return parse_string(p, &out->u.text);
    case 'n': return parse_literal(p, out, JSON_NULL, "null");
    case 't': return parse_literal(p, out, JSON_TRUE, "true");
    case 'f': return parse_literal(p, out, JSON_FALSE, "false");
    default:
        if (c == '-' || is_digit(c))
            return parse_number(p, out);
        return fail_here(p, JSON_ERR_UNEXPECTED_BYTE);
    }
}

json_value *json_parse(const char *data, size_t len, json_error *error)
{
    parser p = {NULL, 0, 0, 0, NULL};
    json_value *root = calloc(1, sizeof *root);
    p.data = (const unsigned char *)data;
    p.len = len;
    p.error = error;
    fail(&p, root ? JSON_OK : JSON_ERR_OUT_OF_MEMORY, 0);
    if (root && parse_value(&p, root)) {
        skip_space(&p);
        if (p.pos == p.len)
            return root;
        fail(&p, JSON_ERR_TRAILING_DATA, p.pos);
    }
    json_free(root);
    return NULL;
}

static int put(buffer *out, const char *s) { return append(out, s, strlen(s)); }

static int write_string(buffer *out, const buffer *s)
{
    static const char hex[] = "0123456789abcdef";
    size_t i;
    int ok = put(out, "\"");
    for (i = 0; ok && i < s->len; i++) {
        unsigned char c = (unsigned char)s->data[i];
        /* The slash has a short escape too but is written as itself. */
        const char *found = c && c != '/' ? strchr(escape_bytes, c) : NULL;
        if (found) {
            char text[2] = {'\\', 0};
            text[1] = escape_letters[found - escape_bytes];
            ok = append(out, text, 2);
        } else if (c < 0x20) {
            char text[6] = {'\\', 'u', '0', '0', 0, 0};
            text[4] = hex[c >> 4];
            text[5] = hex[c & 15];
            ok = append(out, text, 6);
        } else {
            ok = append(out, &s->data[i], 1);
        }
    }
    return ok && put(out, "\"");
}

static int write_value(buffer *out, const json_value *v)
{
    int object = v->type == JSON_OBJECT, ok;
    size_t i;
    switch (v->type) {
    case JSON_NULL:   return put(out, "null");
    case JSON_FALSE:  return put(out, "false");
    case JSON_TRUE:   return put(out, "true");
    case JSON_NUMBER: return append(out, v->u.text.data, v->u.text.len);
    case JSON_STRING: return write_string(out, &v->u.text);
    default:          break;         /* an array or an object */
    }
    ok = put(out, object ? "{" : "[");
    for (i = 0; ok && i < v->u.list.count; i++) {
        const json_member *m = &v->u.list.items[i];
        ok = (!i || put(out, ",")) &&
             (!object || (write_string(out, &m->name) && put(out, ":"))) &&
             write_value(out, &m->value);
    }
    return ok && put(out, object ? "}" : "]");
}

char *json_write(const json_value *value, size_t *len)
{
    buffer out = {NULL, 0, 0};
    if (!write_value(&out, value)) {
        free(out.data);
        return NULL;
    }
    *len = out.len;
    return out.data;
}

const char *json_error_name(json_error_code code)
{
    /* In the order of json_error_code. */
    static const char *const names[] = {
        "ok", "out-of-memory", "unexpected-end", "unexpected-byte",
        "bad-literal", "bad-number", "control-character", "bad-escape",
        "bad-surrogate", "bad-utf8", "too-deep", "trailing-data"
    };
    return (size_t)code < sizeof names / sizeof names[0] ? names[code] : "unknown";
}

const json_value *json_object_get(const json_value *value,
                                  const char *name, size_t name_len)
{
    size_t i;
    if (value->type != JSON_OBJECT)
        return NULL;
    for (i = 0; i < value->u.list.count; i++) {
        const json_member *m = &value->u.list.items[i];
        if (m->name.len == name_len &&
            (!name_len || !memcmp(m->name.data, name, name_len)))
            return &m->value;
    }
    return NULL;
}

const json_value *json_array_get(const json_value *value, size_t index)
{
    if (value->type != JSON_ARRAY || index >= value->u.list.count)
        return NULL;
    return &value->u.list.items[index].value;
}
