/* A small JSON (RFC 8259) reader and writer. C99, standard library only,
 * no global state.
 *
 * Choices where the RFC leaves room:
 *  - Numbers are checked against the grammar and then kept as their own
 *    source text, which the writer copies back. Nothing is converted, so
 *    there is no rounding, no range limit and no dependence on the locale
 *    or the platform ("1E+2" stays "1E+2", "-0" stays "-0").
 *  - Object members keep their order. Duplicate names are all kept;
 *    json_object_get returns the first.
 *  - A \u escape that is a lone or mismatched surrogate is an error.
 *  - \u0000 is accepted: strings and names carry an explicit length.
 *  - No Unicode normalisation: names are compared byte for byte.
 *  - A byte order mark is not skipped; it is an unexpected byte.
 *  - At most JSON_MAX_DEPTH arrays and objects may be open at once.
 *
 * Canonical form written by json_write: no white space; in strings, \" \\
 * \b \f \n \r \t, \u00xx (lower case hex) for the other bytes below 0x20,
 * and every other character as raw UTF-8.
 */
#ifndef JSON_H
#define JSON_H

#include <stddef.h>

#define JSON_MAX_DEPTH 64

typedef struct json_value json_value;

typedef enum {
    JSON_OK,
    JSON_ERR_OUT_OF_MEMORY,
    JSON_ERR_UNEXPECTED_END,   /* the input stops too early */
    JSON_ERR_UNEXPECTED_BYTE,  /* a byte that cannot start or continue here */
    JSON_ERR_BAD_LITERAL,      /* a misspelt true, false or null */
    JSON_ERR_BAD_NUMBER,
    JSON_ERR_CONTROL_CHARACTER,/* a raw byte below 0x20 in a string */
    JSON_ERR_BAD_ESCAPE,
    JSON_ERR_BAD_SURROGATE,
    JSON_ERR_BAD_UTF8,         /* in a string */
    JSON_ERR_TOO_DEEP,
    JSON_ERR_TRAILING_DATA     /* something after the top-level value */
} json_error_code;

/* offset counts bytes from the start of the buffer. It is the offending byte,
 * except: UNEXPECTED_END gives the length of the input; BAD_ESCAPE and
 * BAD_SURROGATE give the backslash of the escape; BAD_UTF8 gives the first
 * byte of the sequence (also when the input ends inside it); TOO_DEEP gives
 * the bracket that goes one level too far. For OUT_OF_MEMORY it is only the
 * place reached. */
typedef struct {
    json_error_code code;
    size_t offset;
} json_error;

/* Parses exactly len bytes, which may hold anything and need not end with a
 * NUL. data may be NULL if len is 0. Returns a tree to be released with
 * json_free, or NULL with *error filled in. error must not be NULL. */
json_value *json_parse(const char *data, size_t len, json_error *error);

/* Releases a tree returned by json_parse. NULL is accepted. */
void json_free(json_value *value);

/* Returns the canonical text of value in a new buffer (release it with free)
 * and stores its length in *len. A NUL follows the text. NULL if out of
 * memory. value must not be NULL, here and in the accessors below. */
char *json_write(const json_value *value, size_t *len);

/* A short fixed name for an error code, such as "unexpected-end". */
const char *json_error_name(json_error_code code);

/* The first member of an object with this name, or NULL if there is none or
 * value is not an object. The result belongs to the tree. */
const json_value *json_object_get(const json_value *value,
                                  const char *name, size_t name_len);

/* The element at this index, or NULL if it is out of range or value is not an
 * array. The result belongs to the tree. */
const json_value *json_array_get(const json_value *value, size_t index);

#endif
