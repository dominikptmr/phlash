#include "config.h"

#include "keys.h"
#include "tap.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

// syntax in README.md

#define DEFAULT_TAP_MS 300

const char *config_default_path(void) {
    static char path[PATH_MAX];
    const char *home = getenv("HOME");
    snprintf(path, sizeof path, "%s/.config/phlash/config", home ? home : "");
    return path;
}

bool config_create(const char *path) {
    char dir[PATH_MAX];
    strlcpy(dir, path, sizeof dir);
    char *slash = strrchr(dir, '/');
    if (!slash) return false;
    *slash = '\0';
    for (char *p = dir + 1; *p; p++) {
        if (*p != '/') continue;
        *p = '\0';
        mkdir(dir, 0755);
        *p = '/';
    }
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "phlash: cannot create %s: %s\n", dir, strerror(errno));
        return false;
    }

    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) {
        fprintf(stderr, "phlash: cannot create %s: %s\n", path, strerror(errno));
        return false;
    }
    close(fd);
    return true;
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) end--;
    *end = '\0';
    return s;
}

static char *split_word(char *s) {
    char *rest = s;
    while (*rest && !isspace((unsigned char)*rest)) rest++;
    if (*rest) *rest++ = '\0';
    return trim(rest);
}

static int parse_key(const char *s) {
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X') && s[2]) {
        char *end;
        long code = strtol(s, &end, 16);
        return *end == '\0' && code >= 0 && code < 128 ? (int)code : -1;
    }
    return keys_code(s);
}

static bool parse_mod(const char *s, CGEventFlags *mods) {
    for (size_t i = 0; i < keys_modifier_count; i++) {
        const struct modifier *m = &keys_modifiers[i];
        if (!(m->flag & TAP_MOD_MASK) || strcmp(s, m->name) != 0) continue;
        *mods |= m->flag;
        return true;
    }
    return false;
}

struct parsed_combo {
    CGEventFlags mods;
    int hypers;
    int keycode;
};

#define COMBO_WORDS_MAX 8

static const char *parse_combo(char *s, struct parsed_combo *out) {
    char *words[COMBO_WORDS_MAX];
    size_t n = 0;
    for (char *w = strsep(&s, "-"); w; w = strsep(&s, "-")) {
        if (n == COMBO_WORDS_MAX) return "too many parts";
        words[n++] = trim(w);
    }

    *out = (struct parsed_combo){.keycode = -1};
    if (n >= 2 && !*words[n - 1] && !*words[n - 2]) {
        out->keycode = parse_key("-");
        if (out->keycode < 0) return "unknown key";
        n -= 2;
    }
    for (size_t i = 0; i < n; i++) {
        const char *w = words[i];
        if (!*w) return "missing modifier or key";
        if (strcmp(w, "hyper") == 0) {
            out->hypers++;
        } else if (!parse_mod(w, &out->mods)) {
            if (i != n - 1 || out->keycode >= 0) return "unknown modifier";
            out->keycode = parse_key(w);
            if (out->keycode < 0) return "unknown key";
        }
    }
    return NULL;
}

static const char *parse_trigger(char *s, struct binding *b) {
    if (keys_tap_modifier(s, b->tap_keycodes)) {
        b->tap = b->tap_modifier = true;
        return NULL;
    }
    struct parsed_combo c;
    const char *err = parse_combo(s, &c);
    if (err) return err;
    if (c.hypers != 1) return "a trigger needs exactly one 'hyper'";
    b->mods = c.mods;
    b->tap = c.keycode < 0;
    if (!b->tap) b->keycode = (uint16_t)c.keycode;
    return NULL;
}

static const char *parse_shortcut(char *s, struct combo *out) {
    struct parsed_combo c;
    const char *err = parse_combo(s, &c);
    if (err) return err;
    if (c.hypers) return "a shortcut can't contain 'hyper'";
    if (c.keycode < 0) return "a shortcut needs a key";
    *out = (struct combo){.keycode = (uint16_t)c.keycode, .mods = c.mods};
    return NULL;
}

static const char *add_app_tab(struct config *config, const char *name, const struct app_tab *t) {
    for (size_t i = 0; i < config->app_tab_count; i++) {
        if (strcasecmp(config->app_tabs[i].name, name) == 0) return "app already has a tab shortcut";
    }
    config->app_tabs = realloc(config->app_tabs, (config->app_tab_count + 1) * sizeof *config->app_tabs);
    struct app_tab *slot = &config->app_tabs[config->app_tab_count];
    *slot = *t;
    slot->name = strdup(name);
    if (!slot->name) return strerror(errno);
    config->app_tab_count++;
    return NULL;
}

static const char *parse_tab(char *value, struct config *config) {
    char *names = strstr(value, " for ");
    if (!names) return parse_shortcut(value, &config->default_tab);
    *names = '\0';
    names = trim(names + 5);

    struct app_tab t = {0};
    char *shortcut = trim(value);
    if (strcmp(shortcut, "none") == 0) {
        t.none = true;
    } else {
        const char *err = parse_shortcut(shortcut, &t.tab);
        if (err) return err;
    }
    for (char *name = strsep(&names, "|"); name; name = strsep(&names, "|")) {
        name = trim(name);
        if (*name == '\0') return "tab ... for needs app names";
        const char *err = add_app_tab(config, name, &t);
        if (err) return err;
    }
    return NULL;
}

static const char *parse_apps(char *names, struct binding *b) {
    for (char *name = strsep(&names, "|"); name; name = strsep(&names, "|")) {
        name = trim(name);
        if (*name == '\0') return "app needs a name";
        b->apps = realloc(b->apps, (b->app_count + 1) * sizeof *b->apps);
        b->apps[b->app_count] = strdup(name);
        if (!b->apps[b->app_count]) return strerror(errno);
        b->app_count++;
    }
    return NULL;
}

static void binding_free(struct binding *b) {
    free(b->arg);
    for (size_t i = 0; i < b->app_count; i++) free(b->apps[i]);
    free(b->apps);
}

static const char *parse_direction(const char *arg, struct binding *b, const char *usage) {
    if (strcmp(arg, "next") == 0) b->reverse = false;
    else if (strcmp(arg, "prev") == 0) b->reverse = true;
    else return usage;
    return NULL;
}

static const char *parse_action(char *s, struct binding *b) {
    char *verb = s;
    char *arg = split_word(s);

    if (strcmp(verb, "space") == 0) {
        if (strcmp(arg, "back") == 0) {
            b->action = ACTION_SPACE_BACK;
        } else if (strncmp(arg, "cycle", 5) == 0 && (arg[5] == '\0' || isspace((unsigned char)arg[5]))) {
            b->action = ACTION_SPACE_CYCLE;
            char *dir = trim(arg + 5);
            if (strcmp(dir, "prev") == 0) b->reverse = true;
            else if (*dir) return "space cycle takes prev or nothing";
        } else {
            return "space needs back or cycle";
        }
        return NULL;
    }
    if (strcmp(verb, "desktop") == 0) {
        if (*arg) return "desktop takes no argument";
        b->action = ACTION_DESKTOP;
        return NULL;
    }
    if (strcmp(verb, "tab") == 0) {
        b->action = ACTION_TAB;
        return parse_direction(arg, b, "tab needs next or prev");
    }
    if (strcmp(verb, "window") == 0) {
        b->action = ACTION_WINDOW;
        return parse_direction(arg, b, "window needs next or prev");
    }
    if (strcmp(verb, "app") == 0) {
        if (strcmp(arg, "back") == 0) {
            b->action = ACTION_APP_BACK;
            return NULL;
        }
        b->action = ACTION_APP;
        return parse_apps(arg, b);
    }
    if (strcmp(verb, "key") == 0) {
        if (*arg == '\0') return "key needs a shortcut, like cmd-t";
        b->action = ACTION_KEY;
        return parse_shortcut(arg, &b->key);
    }
    if (strcmp(verb, "exec") == 0) {
        if (*arg == '\0') return "exec needs a command";
        b->action = ACTION_EXEC;
        b->arg = strdup(arg);
        return b->arg ? NULL : strerror(errno);
    }
    return "unknown action (space, desktop, app, tab, window, key, exec)";
}

static const char *parse_setting(char *s, struct config *config) {
    char *name = s;
    char *value = split_word(s);
    if (*value == '\0') return "set needs a value";

    if (strcmp(name, "tab") == 0) return parse_tab(value, config);
    if (strcmp(name, "tap-ms") == 0) {
        char *end;
        long ms = strtol(value, &end, 10);
        if (*end != '\0' || ms < 50 || ms > 1000) return "tap-ms needs 50-1000";
        config->tap_ms = (int)ms;
        return NULL;
    }
    if (strcmp(name, "app-window-mod") == 0) {
        config->app_window_mods = 0;
        if (strcmp(value, "none") == 0) return NULL;
        struct parsed_combo c;
        if (parse_combo(value, &c) || c.hypers || c.keycode >= 0) {
            return "app-window-mod needs modifiers (cmd, opt-shift, ...) or none";
        }
        config->app_window_mods = c.mods;
        return NULL;
    }
    return "unknown setting (tab, tap-ms, app-window-mod)";
}

static bool already_bound(const struct config *config, const struct binding *b) {
    if (b->tap_modifier) {
        for (size_t i = 0; i < config->count; i++) {
            const struct binding *other = &config->bindings[i];
            if (other->tap_modifier && other->tap_keycodes[0] == b->tap_keycodes[0] &&
                other->tap_keycodes[1] == b->tap_keycodes[1]) {
                return true;
            }
        }
        return false;
    }
    return b->tap ? config_find_tap(config, b->mods) != NULL
                  : config_find(config, b->keycode, b->mods) != NULL;
}

struct config *config_new(void) {
    struct config *config = calloc(1, sizeof *config);
    config->default_tab = (struct combo){.keycode = 0x30, .mods = kCGEventFlagMaskControl};
    config->tap_ms = DEFAULT_TAP_MS;
    return config;
}

struct config *config_load(const char *path) {
    FILE *file = fopen(path, "r");
    if (!file) {
        fprintf(stderr, "phlash: %s: %s\n", path, strerror(errno));
        return NULL;
    }

    struct config *config = config_new();
    size_t capacity = 0;
    int errors = 0;
    char *line = NULL;
    size_t line_cap = 0;

    for (int lineno = 1; getline(&line, &line_cap, file) > 0; lineno++) {
        char *s = trim(line);
        if (*s == '\0' || *s == '#') continue;

        const char *err;
        struct binding b = {0};
        bool is_binding = false;
        if (strncmp(s, "set", 3) == 0 && isspace((unsigned char)s[3])) {
            err = parse_setting(trim(s + 3), config);
        } else {
            is_binding = true;
            char *colon = strchr(s, ':');
            err = colon ? NULL : "expected ':' between trigger and action";
            if (!err) {
                *colon = '\0';
                err = parse_trigger(trim(s), &b);
            }
            if (!err) err = parse_action(trim(colon + 1), &b);
            if (!err && already_bound(config, &b)) err = "already bound";
        }

        if (err) {
            fprintf(stderr, "phlash: %s:%d: %s\n", path, lineno, err);
            binding_free(&b);
            errors++;
            continue;
        }
        if (!is_binding) continue;

        if (config->count == capacity) {
            capacity = capacity ? capacity * 2 : 32;
            config->bindings = realloc(config->bindings, capacity * sizeof *config->bindings);
        }
        config->bindings[config->count++] = b;
    }

    free(line);
    fclose(file);
    if (errors) {
        config_free(config);
        return NULL;
    }
    return config;
}

void config_free(struct config *config) {
    if (!config) return;
    for (size_t i = 0; i < config->count; i++) binding_free(&config->bindings[i]);
    free(config->bindings);
    for (size_t i = 0; i < config->app_tab_count; i++) free(config->app_tabs[i].name);
    free(config->app_tabs);
    free(config);
}

const struct binding *config_find(const struct config *config, uint16_t keycode,
                                  CGEventFlags mods) {
    for (size_t i = 0; i < config->count; i++) {
        const struct binding *b = &config->bindings[i];
        if (!b->tap && b->keycode == keycode && b->mods == (mods & TAP_MOD_MASK)) return b;
    }
    return NULL;
}

const struct binding *config_find_tap(const struct config *config, CGEventFlags mods) {
    for (size_t i = 0; i < config->count; i++) {
        const struct binding *b = &config->bindings[i];
        if (b->tap && !b->tap_modifier && b->mods == (mods & TAP_MOD_MASK)) return b;
    }
    return NULL;
}

const struct binding *config_find_modifier_tap(const struct config *config, uint16_t keycode) {
    const struct binding *either_side = NULL;
    for (size_t i = 0; i < config->count; i++) {
        const struct binding *b = &config->bindings[i];
        if (!b->tap_modifier) continue;
        bool first = b->tap_keycodes[0] == keycode, second = b->tap_keycodes[1] == keycode;
        if (first && second) return b;
        if ((first || second) && !either_side) either_side = b;
    }
    return either_side;
}
