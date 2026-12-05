/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright (C) 2026 the Nakagawa Recomp authors */

#include "experimental_package.h"
#include "../core/nk_json.h"
#include "../core/nk_shared_helpers.h"
#include "vfpu_tables.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NK_EXPERIMENTAL_DECLARATION_MAX (256u * 1024u)

static bool text_field(const NkJsonNode *obj, const char *key, const char **out) {
    const NkJsonNode *node = nk_json_obj_get(obj, key);
    if (!nk_json_is_string(node)) return false;
    *out = nk_json_get_string(node);
    return true;
}

static bool parse_hex32(const char *text, uint32_t *out) {
    uint32_t value = 0;
    if (!text || text[0] != '0' || text[1] != 'x' || !text[2]) return false;
    for (size_t i = 2; i < 10; ++i) {
        const char c = text[i];
        unsigned digit;
        if (c >= '0' && c <= '9') digit = (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') digit = (unsigned)(c - 'a') + 10u;
        else return false;
        value = (value << 4) | digit;
    }
    if (text[10]) return false;
    *out = value;
    return true;
}

static bool valid_symbol_name(const char *name) {
    if (!name || !*name || strlen(name) >= NK_EXPERIMENTAL_SYMBOL_MAX) return false;
    if (!((name[0] >= 'A' && name[0] <= 'Z') ||
          (name[0] >= 'a' && name[0] <= 'z') || name[0] == '_')) return false;
    for (size_t i = 1; name[i]; ++i) {
        const char c = name[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}

static bool take_access(NkExperimentalPackage *out, const char *address_text,
                        const NkJsonNode *width_node, const char *access_text) {
    uint32_t address = 0, width = 0;
    if (out->access_count >= NK_EXPERIMENTAL_REQUIRED_READ_MAX +
                             NK_EXPERIMENTAL_REQUIRED_WRITE_MAX ||
        !parse_hex32(address_text, &address) ||
        !nk_json_get_uint32(width_node, &width) ||
        (width != 1u && width != 2u && width != 4u) ||
        (address & (width - 1u)) != 0u ||
        (strcmp(access_text, "read") != 0 && strcmp(access_text, "write") != 0)) {
        return false;
    }
    NkExperimentalGuestAccess *access = &out->accesses[out->access_count++];
    access->address = address;
    access->width = width;
    access->writable = strcmp(access_text, "write") == 0;
    return true;
}

static bool read_access_list(NkExperimentalPackage *out, const NkJsonNode *list,
                             bool writes_only) {
    if (!nk_json_is_array(list)) return false;
    for (size_t i = 0; i < nk_json_array_count(list); ++i) {
        const NkJsonNode *item = nk_json_array_get(list, i);
        const char *address = NULL, *access = NULL;
        if (!nk_json_is_object(item) ||
            !text_field(item, "address", &address) ||
            !text_field(item, "access", &access) ||
            (writes_only && strcmp(access, "write") != 0) ||
            !take_access(out, address, nk_json_obj_get(item, "width"), access)) {
            return false;
        }
    }
    return true;
}

static bool read_symbols(NkExperimentalPackage *out, const NkJsonNode *map) {
    if (!nk_json_is_object(map)) return false;
    for (size_t i = 0; i < map->u.obj.count; ++i) {
        const char *name = map->u.obj.members[i].key;
        const char *address_text = NULL;
        if (out->symbol_count >= NK_EXPERIMENTAL_SYMBOL_COUNT_MAX ||
            !valid_symbol_name(name) ||
            !text_field(map, name, &address_text)) {
            return false;
        }
        NkExperimentalGuestSymbol *symbol = &out->symbols[out->symbol_count++];
        snprintf(symbol->name, sizeof(symbol->name), "%s", name);
        if (!parse_hex32(address_text, &symbol->address)) return false;
    }
    return true;
}

static bool read_values(NkExperimentalPackage *out, const NkJsonNode *map) {
    if (!nk_json_is_object(map)) return false;
    for (size_t i = 0; i < map->u.obj.count; ++i) {
        const char *name = map->u.obj.members[i].key;
        uint32_t value = 0;
        if (out->value_count >= NK_EXPERIMENTAL_VALUE_COUNT_MAX ||
            !valid_symbol_name(name) ||
            !nk_json_get_uint32(nk_json_obj_get(map, name), &value)) {
            return false;
        }
        NkExperimentalGuestValue *entry = &out->values[out->value_count++];
        snprintf(entry->name, sizeof(entry->name), "%s", name);
        entry->value = value;
    }
    return true;
}

bool nk_experimental_package_load(const char *path, uint32_t image_base,
                                  const uint8_t *image, size_t image_size,
                                  NkExperimentalPackage *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    out->why = "not loaded";
    if (!path || !path[0] || !image || image_size == 0) return false;
    unsigned char *bytes = NULL;
    size_t size = 0;
    if (nk_read_file_bounded(path, NK_EXPERIMENTAL_DECLARATION_MAX, &bytes, &size) != NK_READ_FILE_OK) {
        out->why = "the declaration is unreadable";
        return false;
    }
    char error[160] = "";
    NkJsonNode *root = nk_json_parse((const char *)bytes, size, error, sizeof(error));
    free(bytes);
    if (!root) {
        out->why = "the declaration is not valid JSON";
        return false;
    }
    const char *status = NULL, *category = NULL, *digest = NULL;
    if (!text_field(root, "status", &status) ||
        strcmp(status, "experimental") != 0 ||
        !text_field(root, "category", &category) ||
        strcmp(category, "guest_memory_code_hook") != 0 ||
        !text_field(root, "executable_sha256", &digest)) {
        out->why = "the declaration has no Experimental guest-memory category";
        nk_json_free(root);
        return false;
    }
    uint8_t hash[32];
    sr_vfpu_sha256(image, image_size, hash);
    static const char hex[] = "0123456789abcdef";
    char actual[65];
    for (size_t i = 0; i < sizeof(hash); ++i) {
        actual[i * 2] = hex[hash[i] >> 4];
        actual[i * 2 + 1] = hex[hash[i] & 15u];
    }
    actual[64] = '\0';
    if (strcmp(actual, digest) != 0) {
        out->why = "the declaration names another executable";
        nk_json_free(root);
        return false;
    }
    const NkJsonNode *addresses = nk_json_obj_get(root, "guest_addresses");
    const NkJsonNode *writes = nk_json_obj_get(root, "frame_input_writes");
    const NkJsonNode *symbols = nk_json_obj_get(root, "guest_symbols");
    const NkJsonNode *values = nk_json_obj_get(root, "guest_values");
    if ((addresses && !read_access_list(out, addresses, false)) ||
        (writes && !read_access_list(out, writes, true)) ||
        (symbols && !read_symbols(out, symbols)) ||
        (values && !read_values(out, values)) ||
        out->access_count == 0 || out->symbol_count == 0) {
        out->why = "the declaration has malformed guest access or symbol data";
        nk_json_free(root);
        return false;
    }
    for (uint32_t i = 0; i < out->symbol_count; ++i) {
        bool access_declared = false;
        for (uint32_t j = 0; j < out->access_count; ++j) {
            if (out->symbols[i].address == out->accesses[j].address) {
                access_declared = true;
                break;
            }
        }
        if (!access_declared) {
            out->why = "a guest symbol is not declared in the access list";
            nk_json_free(root);
            return false;
        }
    }
    (void)image_base;
    out->loaded = true;
    out->why = "";
    snprintf(out->digest, sizeof(out->digest), "%s", actual);
    nk_json_free(root);
    return true;
}

bool nk_experimental_package_symbol(const NkExperimentalPackage *pkg, const char *name,
                                    uint32_t *out_address) {
    if (!pkg || !pkg->loaded || !name || !out_address) return false;
    for (uint32_t i = 0; i < pkg->symbol_count; ++i) {
        if (strcmp(pkg->symbols[i].name, name) == 0) {
            *out_address = pkg->symbols[i].address;
            return true;
        }
    }
    return false;
}

bool nk_experimental_package_value(const NkExperimentalPackage *pkg, const char *name,
                                   uint32_t *out_value) {
    if (!pkg || !pkg->loaded || !name || !out_value) return false;
    for (uint32_t i = 0; i < pkg->value_count; ++i) {
        if (strcmp(pkg->values[i].name, name) == 0) {
            *out_value = pkg->values[i].value;
            return true;
        }
    }
    return false;
}

bool nk_experimental_package_access_ok(const NkExperimentalPackage *pkg,
                                       uint32_t address, uint32_t width, bool write) {
    if (!pkg || !pkg->loaded) return false;
    for (uint32_t i = 0; i < pkg->access_count; ++i) {
        const NkExperimentalGuestAccess *access = &pkg->accesses[i];
        if (access->address == address && access->width == width &&
            (!write || access->writable))
            return true;
    }
    return false;
}
