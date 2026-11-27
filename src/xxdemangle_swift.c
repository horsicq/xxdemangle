/* Copyright (c) 2026 hors<horsicq@gmail.com> */

/* Modern Swift ABI names. Operators are decoded with a bounded value stack. */
#include "xxdemangle_internal.h"
#include <inttypes.h>

#define SWIFT_NODES 512u
#define SWIFT_WORDS 26u
#define SWIFT_ALLOCS 4096u
#define SWIFT_MEMORY (4u * XXD_MAX_OUTPUT)
enum swift_kind {
    SW_IDENT,
    SW_TYPE,
    SW_MARK,
    SW_EFFECT,
    SW_ATTR,
    SW_SIG,
    SW_REQ,
    SW_OPAQUE
};

typedef struct swift_node {
    const char *text, *tail;
    const char **items;
    size_t count;
    int kind, tuple, function;
    char nominal;
} swift_node;

typedef struct swift_parser {
    const char *p, *end;
    swift_node stack[SWIFT_NODES], subs[SWIFT_NODES];
    const char *words[SWIFT_WORDS];
    size_t size, sub_count, word_count;
    void *allocations[SWIFT_ALLOCS];
    size_t allocation_count, bytes;
    int failed;
} swift_parser;

static int swift_letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int swift_word_start(char c)
{
    return !xxd_digit(c) && c != '_' && c != 0;
}

static int swift_word_end(char c, char previous)
{
    if (c == '_' || c == 0) return 1;
    return !(previous >= 'A' && previous <= 'Z') && c >= 'A' && c <= 'Z';
}

static int swift_eat(swift_parser *s, char c)
{
    if (s->p < s->end && *s->p == c) {
        ++s->p;
        return 1;
    }
    return 0;
}

static void *swift_memory(swift_parser *s, size_t n)
{
    void *p;
    if (s->allocation_count == SWIFT_ALLOCS || n > SWIFT_MEMORY - s->bytes) {
        s->failed = 1;
        return NULL;
    }
    p = malloc(n ? n : 1);
    if (!p) {
        s->failed = 1;
        return NULL;
    }
    s->allocations[s->allocation_count++] = p;
    s->bytes += n;
    return p;
}

static const char *swift_copy(swift_parser *s, const char *text, size_t length)
{
    char *copy = (char *)swift_memory(s, length + 1);
    if (!copy) return NULL;
    if (length) memcpy(copy, text, length);
    copy[length] = 0;
    return copy;
}

static int swift_record_words(swift_parser *s, const char *text, size_t length)
{
    size_t i, start = SIZE_MAX;
    for (i = 0; i <= length; ++i) {
        char c = i < length ? text[i] : 0;
        if (start != SIZE_MAX && swift_word_end(c, text[i - 1])) {
            size_t word_length = i - start;
            if (word_length >= 2 && s->word_count < SWIFT_WORDS) {
                const char *word = swift_copy(s, text + start, word_length);
                if (!word) return 0;
                s->words[s->word_count++] = word;
            }
            start = SIZE_MAX;
        }
        if (start == SIZE_MAX && swift_word_start(c)) start = i;
    }
    return 1;
}

static const char *swift_save(swift_parser *s, xxd_buffer *b)
{
    char *p;
    if (b->failed) {
        s->failed = 1;
        xxd_dispose(b);
        return NULL;
    }
    p = (char *)swift_memory(s, b->length + 1);
    if (p) {
        if (b->length) memcpy(p, b->data, b->length);
        p[b->length] = 0;
    }
    xxd_dispose(b);
    return p;
}

static const char *swift_join(swift_parser *s, const char *a, const char *separator, const char *b)
{
    xxd_buffer out = {0};
    if (!a || !b || !xxd_append(&out, a) || !xxd_append(&out, separator) || !xxd_append(&out, b)) {
        xxd_dispose(&out);
        s->failed = 1;
        return NULL;
    }
    return swift_save(s, &out);
}

static int swift_push(swift_parser *s, swift_node n, int substitute)
{
    if (!n.text || s->size == SWIFT_NODES || (substitute && s->sub_count == SWIFT_NODES)) {
        s->failed = 1;
        return 0;
    }
    s->stack[s->size++] = n;
    if (substitute) s->subs[s->sub_count++] = n;
    return 1;
}

static int swift_text(swift_parser *s, int kind, const char *text, int substitute)
{
    swift_node n = {0};
    n.kind = kind;
    n.text = text;
    return swift_push(s, n, substitute);
}

static int swift_pop(swift_parser *s, swift_node *n)
{
    if (!s->size) {
        s->failed = 1;
        return 0;
    }
    *n = s->stack[--s->size];
    return 1;
}

static int swift_number(swift_parser *s, size_t *value, int zero)
{
    size_t n = 0;
    if (s->p == s->end || !xxd_digit(*s->p) || (!zero && *s->p == '0')) return 0;
    do {
        unsigned d = (unsigned)(*s->p++ - '0');
        if (n > (SIZE_MAX - d) / 10u) return 0;
        n = n * 10u + d;
    } while (s->p < s->end && xxd_digit(*s->p));
    *value = n;
    return 1;
}

static int swift_index(swift_parser *s, size_t *value)
{
    if (swift_eat(s, '_')) {
        *value = 0;
        return 1;
    }
    if (!swift_number(s, value, 1) || !swift_eat(s, '_') || *value == SIZE_MAX) return 0;
    ++*value;
    return 1;
}

static const char *swift_param(swift_parser *s, size_t depth, size_t index)
{
    xxd_buffer out = {0};
    char number[32];
    do {
        if (!xxd_char(&out, (char)('A' + index % 26))) break;
        index /= 26;
    } while (index);
    if (depth) {
        snprintf(number, sizeof(number), "%" PRIu64, (uint64_t)depth);
        xxd_append(&out, number);
    }
    return swift_save(s, &out);
}

static const char *swift_gpi(swift_parser *s)
{
    size_t depth = 0, index = 0;
    if (swift_eat(s, 'z')) return swift_param(s, 0, 0);
    if (swift_eat(s, 'd')) {
        if (!swift_index(s, &depth) || !swift_index(s, &index) || depth == SIZE_MAX) return NULL;
        ++depth;
    } else {
        if (!swift_index(s, &index) || index == SIZE_MAX) return NULL;
        ++index;
    }
    return swift_param(s, depth, index);
}

static const char *swift_known(char c)
{
    switch (c) {
        case 'A': return "Swift.AutoreleasingUnsafeMutablePointer";
        case 'a': return "Swift.Array";
        case 'B': return "Swift.BinaryFloatingPoint";
        case 'b': return "Swift.Bool";
        case 'D': return "Swift.Dictionary";
        case 'd': return "Swift.Double";
        case 'E': return "Swift.Encodable";
        case 'e': return "Swift.Decodable";
        case 'F': return "Swift.FloatingPoint";
        case 'f': return "Swift.Float";
        case 'G': return "Swift.RandomNumberGenerator";
        case 'H': return "Swift.Hashable";
        case 'h': return "Swift.Set";
        case 'I': return "Swift.DefaultIndices";
        case 'i': return "Swift.Int";
        case 'J': return "Swift.Character";
        case 'j': return "Swift.Numeric";
        case 'K': return "Swift.BidirectionalCollection";
        case 'k': return "Swift.RandomAccessCollection";
        case 'L': return "Swift.Comparable";
        case 'l': return "Swift.Collection";
        case 'M': return "Swift.MutableCollection";
        case 'm': return "Swift.RangeReplaceableCollection";
        case 'N': return "Swift.ClosedRange";
        case 'n': return "Swift.Range";
        case 'O': return "Swift.ObjectIdentifier";
        case 'P': return "Swift.UnsafePointer";
        case 'p': return "Swift.UnsafeMutablePointer";
        case 'Q': return "Swift.Equatable";
        case 'q': return "Swift.Optional";
        case 'R': return "Swift.UnsafeBufferPointer";
        case 'r': return "Swift.UnsafeMutableBufferPointer";
        case 'S': return "Swift.String";
        case 's': return "Swift.Substring";
        case 'T': return "Swift.Sequence";
        case 't': return "Swift.IteratorProtocol";
        case 'U': return "Swift.UnsignedInteger";
        case 'u': return "Swift.UInt";
        case 'V': return "Swift.UnsafeRawPointer";
        case 'v': return "Swift.UnsafeMutableRawPointer";
        case 'W': return "Swift.UnsafeRawBufferPointer";
        case 'w': return "Swift.UnsafeMutableRawBufferPointer";
        case 'X': return "Swift.RangeExpression";
        case 'x': return "Swift.Strideable";
        case 'Y': return "Swift.RawRepresentable";
        case 'y': return "Swift.StringProtocol";
        case 'Z': return "Swift.SignedInteger";
        case 'z': return "Swift.BinaryInteger";
        default: return NULL;
    }
}

static int swift_standard(swift_parser *s)
{
    const char *known;
    size_t count = 1, i;
    char c;
    if (swift_eat(s, 'g')) {
        swift_node inner;
        xxd_buffer out = {0};
        if (!swift_pop(s, &inner) || inner.kind != SW_TYPE) return 0;
        if (inner.function) xxd_char(&out, '(');
        xxd_append(&out, inner.text);
        if (inner.function) xxd_char(&out, ')');
        xxd_char(&out, '?');
        return swift_text(s, SW_TYPE, swift_save(s, &out), 1);
    }
    if (swift_eat(s, 'C')) return swift_text(s, SW_IDENT, "__C_Synthesized", 0);
    if (swift_eat(s, 'o')) return swift_text(s, SW_IDENT, "__C", 0);
    if (swift_eat(s, 'c')) {
        if (s->p == s->end) return 0;
        c = *s->p++;
        switch (c) {
            case 'A': known = "Swift.Actor"; break;
            case 'C': known = "Swift.CheckedContinuation"; break;
            case 'c': known = "Swift.UnsafeContinuation"; break;
            case 'E': known = "Swift.CancellationError"; break;
            case 'e': known = "Swift.UnownedSerialExecutor"; break;
            case 'F': known = "Swift.Executor"; break;
            case 'f': known = "Swift.SerialExecutor"; break;
            case 'G': known = "Swift.TaskGroup"; break;
            case 'g': known = "Swift.ThrowingTaskGroup"; break;
            case 'I': known = "Swift.AsyncIteratorProtocol"; break;
            case 'i': known = "Swift.AsyncSequence"; break;
            case 'J': known = "Swift.UnownedJob"; break;
            case 'M': known = "Swift.MainActor"; break;
            case 'P': known = "Swift.TaskPriority"; break;
            case 'S': known = "Swift.AsyncStream"; break;
            case 's': known = "Swift.AsyncThrowingStream"; break;
            case 'T': known = "Swift.Task"; break;
            case 't': known = "Swift.UnsafeCurrentTask"; break;
            default: return 0;
        }
    } else {
        if (s->p < s->end && xxd_digit(*s->p) && (!swift_number(s, &count, 0) || count > SWIFT_NODES)) return 0;
        if (s->p == s->end) return 0;
        known = swift_known(*s->p++);
    }
    if (!known) return 0;
    for (i = 0; i < count; ++i)
        if (!swift_text(s, SW_TYPE, known, 0)) return 0;
    return 1;
}

static int swift_nominal(swift_parser *s, char kind)
{
    swift_node name, context, n = {0};
    if (!swift_pop(s, &name) || !swift_pop(s, &context) || name.kind != SW_IDENT || (context.kind != SW_TYPE && context.kind != SW_IDENT)) return 0;
    if (strstr(context.text, " -> ") || strstr(context.text, " : ")) return 0;
    n.kind = SW_TYPE;
    n.nominal = kind;
    n.text = swift_join(s, context.text, ".", name.text);
    return swift_push(s, n, 1);
}

static int swift_generic(swift_parser *s)
{
    size_t marker = s->size, i, count;
    swift_node base;
    xxd_buffer out = {0};
    while (marker && s->stack[marker - 1].kind != SW_MARK) --marker;
    if (!marker || strcmp(s->stack[marker - 1].text, "y") || marker < 2) return 0;
    count = s->size - marker;
    if (!count) return 0;
    base = s->stack[marker - 2];
    if (base.kind != SW_TYPE) return 0;
    for (i = marker; i < s->size; ++i)
        if (s->stack[i].kind != SW_TYPE) return 0;
    if (!strcmp(base.text, "Swift.Array") && count == 1) {
        xxd_char(&out, '[');
        xxd_append(&out, s->stack[marker].text);
        xxd_char(&out, ']');
    } else if (!strcmp(base.text, "Swift.Optional") && count == 1) {
        int parens = s->stack[marker].function;
        if (parens) xxd_char(&out, '(');
        xxd_append(&out, s->stack[marker].text);
        if (parens) xxd_char(&out, ')');
        xxd_char(&out, '?');
    } else if (!strcmp(base.text, "Swift.Dictionary") && count == 2) {
        xxd_char(&out, '[');
        xxd_append(&out, s->stack[marker].text);
        xxd_append(&out, " : ");
        xxd_append(&out, s->stack[marker + 1].text);
        xxd_char(&out, ']');
    } else {
        xxd_append(&out, base.text);
        xxd_char(&out, '<');
        for (i = marker; i < s->size; ++i) {
            if (i != marker) xxd_append(&out, ", ");
            xxd_append(&out, s->stack[i].text);
        }
        xxd_char(&out, '>');
    }
    s->size = marker - 2;
    return swift_text(s, SW_TYPE, swift_save(s, &out), 1);
}

static int swift_tuple(swift_parser *s)
{
    size_t marker = s->size, start, i, count = 0;
    swift_node n = {0};
    xxd_buffer out = {0};
    while (marker && s->stack[marker - 1].kind != SW_MARK) --marker;
    if (!marker) return 0;
    start = marker;
    if (!strcmp(s->stack[marker - 1].text, "_")) {
        if (marker < 2) return 0;
        start = marker - 2;
        if (s->stack[start].kind == SW_IDENT) {
            if (!start) return 0;
            --start;
        }
        if (s->stack[start].kind != SW_TYPE) return 0;
    } else if (strcmp(s->stack[marker - 1].text, "y")) return 0;
    n.items = (const char **)swift_memory(s, (s->size - start + 1) * sizeof(*n.items));
    if (!n.items) return 0;
    xxd_char(&out, '(');
    for (i = start; i < s->size;) {
        const char *type;
        if (i == marker - 1) {
            ++i;
            continue;
        }
        if (s->stack[i].kind != SW_TYPE) {
            xxd_dispose(&out);
            return 0;
        }
        type = s->stack[i++].text;
        if (count) xxd_append(&out, ", ");
        if (i < s->size && s->stack[i].kind == SW_IDENT) {
            xxd_append(&out, s->stack[i++].text);
            xxd_append(&out, ": ");
        }
        n.items[count++] = type;
        xxd_append(&out, type);
    }
    xxd_char(&out, ')');
    s->size = start < marker ? start : marker - 1;
    n.kind = SW_TYPE;
    n.tuple = 1;
    n.count = count;
    n.text = swift_save(s, &out);
    return swift_push(s, n, 0);
}

static size_t swift_param_count(swift_node n)
{
    return n.tuple ? n.count : n.kind == SW_MARK ? 0 : 1;
}

static int swift_params(swift_parser *s, xxd_buffer *b, swift_node params, int labels)
{
    size_t n = swift_param_count(params), i;
    const char *names[SWIFT_NODES];
    int labeled = 0;
    if (labels) {
        if (s->size && s->stack[s->size - 1].kind == SW_MARK && !strcmp(s->stack[s->size - 1].text, "y")) --s->size;
        else if (n) {
            for (i = n; i > 0; --i) {
                swift_node label;
                if (!swift_pop(s, &label) || (label.kind != SW_IDENT && !(label.kind == SW_MARK && !strcmp(label.text, "_")))) return 0;
                names[i - 1] = label.text;
            }
            labeled = 1;
        }
    }
    if (!labeled && params.tuple && params.text && *params.text) return xxd_append(b, params.text);
    if (!xxd_char(b, '(')) return 0;
    for (i = 0; i < n; ++i) {
        if (i && !xxd_append(b, ", ")) return 0;
        if (labeled && (!xxd_append(b, names[i]) || !xxd_append(b, ": "))) return 0;
        if (!xxd_append(b, params.tuple ? params.items[i] : params.text)) return 0;
    }
    return xxd_char(b, ')');
}

static int swift_function(swift_parser *s, int entity, const char *convention)
{
    swift_node params, result, name, context, fn = {0};
    xxd_buffer out = {0}, effects = {0}, attributes = {0}, parameter_text = {0}, tail = {0};
    const char *sig = "";
    size_t count;
    int ok = 0;
    if (s->size && s->stack[s->size - 1].kind == SW_SIG) sig = s->stack[--s->size].text;
    while (s->size && (s->stack[s->size - 1].kind == SW_EFFECT || s->stack[s->size - 1].kind == SW_ATTR)) {
        swift_node effect = s->stack[--s->size];
        if (effect.kind == SW_ATTR) xxd_append(&attributes, effect.text);
        else {
            xxd_buffer next = {0};
            xxd_append(&next, effect.text);
            xxd_append_n(&next, effects.data, effects.length);
            xxd_dispose(&effects);
            effects = next;
        }
    }
    if (!swift_pop(s, &params) || !swift_pop(s, &result) || (params.kind != SW_TYPE && params.kind != SW_MARK) || (result.kind != SW_TYPE && result.kind != SW_MARK))
        goto done;
    if (!swift_params(s, &parameter_text, params, entity)) goto done;
    xxd_append_n(&tail, effects.data, effects.length);
    xxd_append(&tail, " -> ");
    xxd_append(&tail, result.kind == SW_MARK ? "()" : result.text);
    if (entity) {
        if (!swift_pop(s, &name) || !swift_pop(s, &context) || name.kind != SW_IDENT || (context.kind != SW_IDENT && context.kind != SW_TYPE)) goto done;
        xxd_append(&out, context.text);
        xxd_char(&out, '.');
        xxd_append(&out, name.text);
        xxd_append(&out, sig);
    } else {
        if (*sig) goto done;
        xxd_append_n(&out, attributes.data, attributes.length);
        xxd_append(&out, convention);
    }
    xxd_append_n(&out, parameter_text.data, parameter_text.length);
    xxd_append_n(&out, tail.data, tail.length);
    fn.kind = SW_TYPE;
    fn.function = !entity;
    if (!entity) {
        count = swift_param_count(params);
        fn.items = (const char **)swift_memory(s, (count + 1) * sizeof(*fn.items));
        if (!fn.items) goto done;
        if (params.tuple) {
            size_t i;
            for (i = 0; i < count; ++i) fn.items[i] = params.items[i];
        } else if (count) fn.items[0] = params.text;
        fn.count = count;
        fn.tail = swift_save(s, &tail);
    }
    fn.text = swift_save(s, &out);
    ok = swift_push(s, fn, 0);
done:
    xxd_dispose(&out);
    xxd_dispose(&effects);
    xxd_dispose(&attributes);
    xxd_dispose(&parameter_text);
    xxd_dispose(&tail);
    return ok;
}

static const char *swift_accessor(char c)
{
    switch (c) {
        case 'g':
        case 'G': return ".getter";
        case 's': return ".setter";
        case 'm': return ".materializeForSet";
        case 'w': return ".willset";
        case 'W': return ".didset";
        case 'r': return ".read";
        case 'M': return ".modify";
        case 'x': return ".modify2";
        case 'p': return "";
        default: return NULL;
    }
}

static int swift_variable(swift_parser *s, int subscript)
{
    swift_node type, name = {0}, context;
    xxd_buffer out = {0}, params = {0};
    const char *suffix;
    char acc;
    int ok = 0;
    if (s->p == s->end) return 0;
    acc = *s->p++;
    suffix = swift_accessor(acc);
    if (!suffix || !swift_pop(s, &type) || type.kind != SW_TYPE) return 0;
    if (subscript && type.function) {
        swift_node tuple = type;
        tuple.tuple = 1;
        tuple.text = "";
        if (!swift_params(s, &params, tuple, 1)) goto done;
    } else if (s->size && s->stack[s->size - 1].kind == SW_MARK && !strcmp(s->stack[s->size - 1].text, "y")) --s->size;
    if (!subscript && (!swift_pop(s, &name) || name.kind != SW_IDENT)) goto done;
    if (!swift_pop(s, &context) || (context.kind != SW_IDENT && context.kind != SW_TYPE)) goto done;
    xxd_append(&out, context.text);
    xxd_char(&out, '.');
    xxd_append(&out, subscript ? "subscript" : name.text);
    xxd_append(&out, suffix);
    if (subscript && type.function) {
        if (acc != 'p') xxd_append(&out, " : ");
        xxd_append_n(&out, params.data, params.length);
        xxd_append(&out, type.tail);
    } else {
        xxd_append(&out, " : ");
        xxd_append(&out, type.text);
    }
    ok = swift_text(s, SW_TYPE, swift_save(s, &out), 0);
done:
    xxd_dispose(&out);
    xxd_dispose(&params);
    return ok;
}

static int swift_substitution(swift_parser *s)
{
    size_t repeat = 1;
    while (s->p < s->end) {
        size_t index, i;
        char c;
        int numbered = xxd_digit(*s->p);
        if (numbered) {
            if (!swift_number(s, &repeat, 1) || repeat > SWIFT_NODES) return 0;
        }
        if (s->p == s->end) return 0;
        c = *s->p++;
        if (c == '_') {
            index = numbered ? repeat + 27 : 26;
            if (index >= s->sub_count) return 0;
            return swift_push(s, s->subs[index], 0);
        }
        if (c >= 'A' && c <= 'Z') index = (size_t)(c - 'A');
        else if (c >= 'a' && c <= 'z') index = (size_t)(c - 'a');
        else return 0;
        if (index >= s->sub_count) return 0;
        for (i = 0; i < (repeat ? repeat : 1); ++i)
            if (!swift_push(s, s->subs[index], 0)) return 0;
        if (c >= 'A' && c <= 'Z') return 1;
        repeat = 1;
    }
    return 0;
}

static int swift_signature(swift_parser *s, int explicit_count)
{
    size_t n = 1, i, start;
    xxd_buffer out = {0};
    if (explicit_count) {
        if (swift_eat(s, 'z')) n = 0;
        else if (s->p < s->end && *s->p == 'l') n = 0;
        else {
            if (!swift_index(s, &n) || n >= 64) return 0;
            ++n;
        }
        if (!swift_eat(s, 'l')) return 0;
    }
    start = s->size;
    while (start && s->stack[start - 1].kind == SW_REQ) --start;
    xxd_char(&out, '<');
    for (i = 0; i < n; ++i) {
        if (i) xxd_append(&out, ", ");
        xxd_append(&out, swift_param(s, 0, i));
    }
    if (start != s->size) {
        xxd_append(&out, " where ");
        for (i = start; i < s->size; ++i) {
            if (i != start) xxd_append(&out, ", ");
            xxd_append(&out, s->stack[i].text);
        }
    }
    xxd_char(&out, '>');
    s->size = start;
    return swift_text(s, SW_SIG, swift_save(s, &out), 0);
}

static int swift_requirement(swift_parser *s)
{
    const char *subject, *separator = ": ";
    swift_node type, context;
    char c;
    if (s->p == s->end) return 0;
    c = *s->p;
    if (c == 's' || c == 'b') {
        ++s->p;
        if (c == 's') separator = " == ";
    } else if (c != 'z' && c != 'd' && c != '_' && !xxd_digit(c)) return 0;
    subject = swift_gpi(s);
    if (!subject || !swift_pop(s, &type)) return 0;
    if (type.kind == SW_IDENT) {
        if (!swift_pop(s, &context)) return 0;
        type.text = swift_join(s, context.text, ".", type.text);
    } else if (type.kind != SW_TYPE) return 0;
    return swift_text(s, SW_REQ, swift_join(s, subject, separator, type.text), 0);
}

static int swift_wrap(swift_parser *s, const char *prefix, const char *suffix)
{
    swift_node inner;
    xxd_buffer out = {0};
    if (!swift_pop(s, &inner) || inner.kind != SW_TYPE) return 0;
    xxd_append(&out, prefix);
    xxd_append(&out, inner.text);
    xxd_append(&out, suffix);
    inner.text = swift_save(s, &out);
    return swift_push(s, inner, 0);
}

static int swift_opaque_type(swift_parser *s)
{
    swift_node context;
    size_t index;
    char number[32];
    xxd_buffer out = {0};
    for (;;) {
        while (s->size && s->stack[s->size - 1].kind == SW_TYPE) --s->size;
        if (!s->size) return 0;
        if (s->stack[s->size - 1].kind == SW_MARK && !strcmp(s->stack[s->size - 1].text, "y")) {
            --s->size;
            break;
        }
        if (s->stack[s->size - 1].kind != SW_MARK || strcmp(s->stack[s->size - 1].text, "_")) return 0;
        --s->size;
    }
    if (!swift_pop(s, &context) || context.kind != SW_OPAQUE) return 0;
    if (!swift_index(s, &index)) return 0;
    snprintf(number, sizeof(number), "%" PRIu64, (uint64_t)index);
    xxd_append(&out, "<<opaque return type of ");
    xxd_append(&out, context.text);
    xxd_append(&out, ">>.");
    xxd_append(&out, number);
    return swift_text(s, SW_TYPE, swift_save(s, &out), 1);
}

static int swift_builtin(swift_parser *s)
{
    const char *name;
    char c, text[80];
    size_t n;
    if (s->p == s->end) return 0;
    c = *s->p++;
    switch (c) {
        case 'p': name = "Builtin.RawPointer"; break;
        case 'o': name = "Builtin.NativeObject"; break;
        case 'O': name = "Builtin.UnknownObject"; break;
        case 'b': name = "Builtin.BridgeObject"; break;
        case 't': name = "Builtin.SILToken"; break;
        case 'w': name = "Builtin.Word"; break;
        case 'i':
        case 'f':
            if (!swift_number(s, &n, 0) || !swift_eat(s, '_')) return 0;
            snprintf(text, sizeof(text), c == 'i' ? "Builtin.Int%" PRIu64 : "Builtin.FPIEEE%" PRIu64, (uint64_t)n);
            {
                xxd_buffer out = {0};
                xxd_append(&out, text);
                return swift_text(s, SW_TYPE, swift_save(s, &out), 0);
            }
        default: return 0;
    }
    return swift_text(s, SW_TYPE, name, 0);
}

static int swift_special_function(swift_parser *s)
{
    char c;
    size_t index;
    swift_node context, type;
    xxd_buffer out = {0}, params = {0};
    int ok = 0;
    if (s->p == s->end) return 0;
    c = *s->p++;
    if (c == 'd' || c == 'D') return swift_wrap(s, "", c == 'd' ? ".deinit" : ".__deallocating_deinit");
    if (c == 'i') return swift_wrap(s, "variable initialization expression of ", "");
    if (c == 'U' || c == 'u') {
        swift_node function;
        size_t closure_index;
        char number[32];
        if (!swift_index(s, &closure_index) || closure_index == SIZE_MAX || !swift_pop(s, &function) || function.kind != SW_TYPE || !function.function ||
            !swift_pop(s, &context) || context.kind != SW_TYPE)
            return 0;
        snprintf(number, sizeof(number), "%" PRIu64, (uint64_t)(closure_index + 1));
        xxd_append(&out, c == 'U' ? "closure #" : "implicit closure #");
        xxd_append(&out, number);
        xxd_char(&out, ' ');
        xxd_append(&out, function.text);
        xxd_append(&out, " in ");
        xxd_append(&out, context.text);
        ok = swift_text(s, SW_TYPE, swift_save(s, &out), 0);
        goto done;
    }
    if (c == 'A') {
        char text[80];
        if (!swift_index(s, &index)) return 0;
        snprintf(text, sizeof(text), "default argument %" PRIu64 " of ", (uint64_t)index);
        return swift_wrap(s, text, "");
    }
    if (c != 'C' && c != 'c') return 0;
    if (!swift_pop(s, &type) || !type.function) return 0;
    {
        swift_node tuple = type;
        tuple.tuple = 1;
        tuple.text = "";
        /* Constructor parameters always have a label list. */
        if (!swift_params(s, &params, tuple, 1)) goto done;
    }
    if (!swift_pop(s, &context) || context.kind != SW_TYPE) goto done;
    xxd_append(&out, context.text);
    xxd_append(&out, c == 'C' && context.nominal == 'C' ? ".__allocating_init" : ".init");
    xxd_append_n(&out, params.data, params.length);
    xxd_append(&out, type.tail);
    ok = swift_text(s, SW_TYPE, swift_save(s, &out), 0);
done:
    xxd_dispose(&out);
    xxd_dispose(&params);
    return ok;
}

static int swift_operator(swift_parser *s)
{
    char c;
    size_t n;
    swift_node inner;
    const char *name;
    if (s->p == s->end) return 0;
    if (xxd_digit(*s->p)) {
        xxd_buffer out = {0};
        int word_substitutions = 0;
        if (swift_eat(s, '0')) {
            /* A second zero introduces a punycoded identifier, which this
             * compact parser deliberately leaves to the full Swift runtime. */
            if (s->p == s->end || *s->p == '0') goto identifier_fail;
            word_substitutions = 1;
        }
        do {
            while (word_substitutions && s->p < s->end && swift_letter(*s->p)) {
                char word = *s->p++;
                size_t index = (size_t)(word >= 'a' && word <= 'z' ? word - 'a' : word - 'A');
                if (index >= s->word_count || !xxd_append(&out, s->words[index])) goto identifier_fail;
                if (word >= 'A' && word <= 'Z') word_substitutions = 0;
            }
            if (swift_eat(s, '0')) break;
            if (!swift_number(s, &n, 0) || n > (size_t)(s->end - s->p) || !xxd_append_n(&out, s->p, n) || !swift_record_words(s, s->p, n)) goto identifier_fail;
            s->p += n;
        } while (word_substitutions);
        if (!out.length) goto identifier_fail;
        return swift_text(s, SW_IDENT, swift_save(s, &out), 1);
    identifier_fail:
        xxd_dispose(&out);
        return 0;
    }
    c = *s->p++;
    switch (c) {
        case 'S': return swift_standard(s);
        case 's': return swift_text(s, SW_IDENT, "Swift", 0);
        case 'B': return swift_builtin(s);
        case 'C':
        case 'V':
        case 'O':
        case 'a':
        case 'P': return swift_nominal(s, c);
        case 'y': return swift_text(s, SW_MARK, "y", 0);
        case '_': return swift_text(s, SW_MARK, "_", 0);
        case 'G': return swift_generic(s);
        case 't': return swift_tuple(s);
        case 'F': return swift_function(s, 1, "");
        case 'c': return swift_function(s, 0, "");
        case 'D': return s->size && s->stack[s->size - 1].kind == SW_TYPE;
        case 'A': return swift_substitution(s);
        case 'x': return swift_text(s, SW_TYPE, "A", 0);
        case 'q': {
            size_t depth = 0, index;
            if (swift_eat(s, 'd')) {
                if (!swift_index(s, &depth) || !swift_index(s, &index) || depth == SIZE_MAX) return 0;
                ++depth;
            } else {
                if (!swift_index(s, &index) || index == SIZE_MAX) return 0;
                ++index;
            }
            return swift_text(s, SW_TYPE, swift_param(s, depth, index), 0);
        }
        case 'm': return swift_wrap(s, "", ".Type");
        case 'z': return swift_wrap(s, "inout ", "");
        case 'n': return swift_wrap(s, "__owned ", "");
        case 'h': return swift_wrap(s, "__shared ", "");
        case 'd': return swift_wrap(s, "", "...");
        case 'K': return swift_text(s, SW_EFFECT, " throws", 0);
        case 'Y':
            if (s->p == s->end) return 0;
            c = *s->p++;
            if (c == 'a') return swift_text(s, SW_EFFECT, " async", 0);
            if (c == 'b') return swift_text(s, SW_ATTR, "@Sendable ", 0);
            if (c == 't') return swift_wrap(s, "_const ", "");
            if (c == 'k') return swift_wrap(s, "@noDerivative ", "");
            if (c == 'i') return swift_wrap(s, "isolated ", "");
            return 0;
        case 'X':
            if (s->p == s->end) return 0;
            c = *s->p++;
            if (c == 'l') {
                if (s->size && s->stack[s->size - 1].kind == SW_MARK && !strcmp(s->stack[s->size - 1].text, "y")) --s->size;
                return swift_text(s, SW_TYPE, "AnyObject", 0);
            }
            if (c == 'p') return swift_wrap(s, "", ".Type");
            name = c == 'E' ? "" : c == 'f' ? "@convention(thin) " : c == 'C' ? "@convention(c) " : c == 'B' ? "@convention(block) " : NULL;
            return name && swift_function(s, 0, name);
        case 'l': return swift_signature(s, 0);
        case 'r': return swift_signature(s, 1);
        case 'R': return swift_requirement(s);
        case 'v': return swift_variable(s, 0);
        case 'i': return swift_variable(s, 1);
        case 'f': return swift_special_function(s);
        case 'Z': return swift_wrap(s, "static ", "");
        case 'Q':
            if (swift_eat(s, 'z')) name = swift_param(s, 0, 0);
            else if (swift_eat(s, 'y')) name = swift_gpi(s);
            else if (swift_eat(s, 'r')) return swift_text(s, SW_TYPE, "some", 0);
            else if (swift_eat(s, 'O')) {
                if (!swift_pop(s, &inner) || inner.kind != SW_TYPE) return 0;
                inner.kind = SW_OPAQUE;
                return swift_push(s, inner, 0);
            } else if (swift_eat(s, 'o')) return swift_opaque_type(s);
            else return 0;
            if (!name || !swift_pop(s, &inner) || inner.kind != SW_IDENT) return 0;
            return swift_text(s, SW_TYPE, swift_join(s, name, ".", inner.text), 1);
        case 'E': {
            swift_node module, type;
            xxd_buffer out = {0};
            const char *sig = "";
            if (s->size && s->stack[s->size - 1].kind == SW_SIG) sig = s->stack[--s->size].text;
            if (!swift_pop(s, &module) || !swift_pop(s, &type) || module.kind != SW_IDENT || type.kind != SW_TYPE) return 0;
            xxd_append(&out, "(extension in ");
            xxd_append(&out, module.text);
            xxd_append(&out, "):");
            xxd_append(&out, type.text);
            xxd_append(&out, sig);
            type.text = swift_save(s, &out);
            return swift_push(s, type, 0);
        }
        case 'T':
            if (s->p == s->end) return 0;
            c = *s->p++;
            name = c == 'o' ? "@objc " : c == 'O' ? "@nonobjc " : c == 'm' ? "merged " : c == 'j' ? "dispatch thunk of " : c == 'q' ? "method descriptor for " : NULL;
            return name && swift_wrap(s, name, "");
        case 'M':
            if (s->p == s->end) return 0;
            c = *s->p++;
            name = c == 'a'   ? "type metadata accessor for "
                   : c == 'n' ? "nominal type descriptor for "
                   : c == 'p' ? "protocol descriptor for "
                   : c == 'o' ? "class metadata base offset for "
                   : c == 'u' ? "method lookup function for "
                   : c == 'V' ? "property descriptor for "
                   : c == 'f' ? "full type metadata for "
                   : c == 'm' ? "metaclass for "
                   : c == 'F' ? "reflection metadata field descriptor "
                              : NULL;
            return name && swift_wrap(s, name, "");
        case 'W':
            if (swift_eat(s, 'V')) return swift_wrap(s, "value witness table for ", "");
            if (swift_eat(s, 'C')) return swift_wrap(s, "enum case for ", "");
            return 0;
        case 'u':
            if (s->end - s->p >= 2 && s->p[0] == 'f' && s->p[1] == 'C' && s->size >= 3) {
                const char *signature = "";
                swift_node function, label, context;
                xxd_buffer out = {0};
                if (s->stack[s->size - 1].kind == SW_SIG) signature = s->stack[--s->size].text;
                if (s->size < 3) return 0;
                function = s->stack[s->size - 1];
                label = s->stack[s->size - 2];
                context = s->stack[s->size - 3];
                if (!function.function || function.count != 1 || label.kind != SW_IDENT || context.kind != SW_TYPE) return 0;
                s->p += 2;
                xxd_append(&out, context.text);
                xxd_append(&out, ".init");
                xxd_append(&out, signature);
                xxd_char(&out, '(');
                xxd_append(&out, label.text);
                xxd_append(&out, ": ");
                xxd_append(&out, function.items[0]);
                xxd_char(&out, ')');
                xxd_append(&out, function.tail);
                s->size -= 3;
                return swift_text(s, SW_TYPE, swift_save(s, &out), 0);
            }
            return 1;
        case 'p':
            if (s->size && s->stack[s->size - 1].kind == SW_MARK && !strcmp(s->stack[s->size - 1].text, "y")) {
                --s->size;
                return swift_text(s, SW_TYPE, "Any", 0);
            }
            return 0;
        default: return 0;
    }
}

char *xxd_swift(const char *symbol)
{
    const char *body;
    swift_parser *s;
    char *result = NULL;
    size_t i;
    if (xxd_starts(symbol, "_TtCs")) {
        const char *p = symbol + 5, *end = symbol + strlen(symbol), *name;
        size_t length;
        xxd_buffer out = {0};
        if (!xxd_length(&p, end, &length)) return NULL;
        name = p;
        if ((size_t)(end - name) != length || !xxd_append(&out, "Swift.") || !xxd_append_n(&out, name, length)) {
            xxd_dispose(&out);
            return NULL;
        }
        return xxd_take(&out);
    }
    if (xxd_starts(symbol, "_$s") || xxd_starts(symbol, "_$S")) body = symbol + 3;
    else if (xxd_starts(symbol, "$s") || xxd_starts(symbol, "$S")) body = symbol + 2;
    else if (symbol[0] == 's' && xxd_digit(symbol[1])) body = symbol + 1;
    else return NULL;
    s = (swift_parser *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->p = body;
    s->end = symbol + strlen(symbol);
    while (s->p < s->end && !s->failed)
        if (!swift_operator(s)) s->failed = 1;
    if (!s->failed && s->size == 1 && s->stack[0].kind == SW_TYPE) result = xxd_strdup(s->stack[0].text);
    for (i = 0; i < s->allocation_count; ++i) free(s->allocations[i]);
    free(s);
    return result;
}
