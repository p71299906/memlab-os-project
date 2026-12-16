#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char algorithm[16];
    char mode[16];
    int memory_size;
    int frame_count;
    int page_size;
    int request_size;
    int request_id;
    int *addresses;
    int *references;
    size_t address_count;
    size_t reference_count;
} Request;

static void print_error(const char *message) {
    printf("{\"ok\":false,\"error\":\"%s\"}\n", message);
}

static char *extract_string(const char *json, const char *key, char *output, size_t size) {
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *pos = strstr(json, pattern);
    if (!pos) return NULL;
    pos = strchr(pos + strlen(pattern), ':');
    if (!pos) return NULL;
    pos = strchr(pos, '"');
    if (!pos) return NULL;
    pos++;
    size_t i = 0;
    while (*pos && *pos != '"' && i + 1 < size) output[i++] = *pos++;
    output[i] = '\0';
    return i ? output : NULL;
}

static int extract_int(const char *json, const char *key, int *value) {
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *pos = strstr(json, pattern);
    if (!pos) return 0;
    pos = strchr(pos + strlen(pattern), ':');
    if (!pos) return 0;
    errno = 0;
    char *end;
    long number = strtol(pos + 1, &end, 10);
    if (errno || end == pos + 1 || number < 0 || number > INT_MAX) return 0;
    *value = (int)number;
    return 1;
}

static int *extract_int_array(const char *json, const char *key, size_t *count) {
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *pos = strstr(json, pattern);
    if (!pos) return NULL;
    pos = strchr(pos + strlen(pattern), ':');
    if (!pos) return NULL;
    pos = strchr(pos, '[');
    if (!pos) return NULL;
    int *items = calloc(32, sizeof(*items));
    if (!items) return NULL;
    size_t n = 0;
    pos++;
    while (*pos && n < 32) {
        while (isspace((unsigned char)*pos)) pos++;
        if (*pos == ']') break;
        if (!isdigit((unsigned char)*pos)) break;
        char *end;
        long number = strtol(pos, &end, 10);
        if (end == pos || number < 0) break;
        items[n++] = (int)number;
        pos = end;
        while (*pos && *pos != ',' && *pos != ']') pos++;
        if (*pos == ',') pos++;
    }
    *count = n;
    if (!n) { free(items); return NULL; }
    return items;
}

static bool parse_request(const char *json, Request *request) {
    memset(request, 0, sizeof(*request));
    if (!extract_string(json, "mode", request->mode, sizeof(request->mode))) return false;
    if (!extract_string(json, "algorithm", request->algorithm, sizeof(request->algorithm))) {
        strcpy(request->algorithm, "");
    }
    if (!extract_int(json, "memory_size", &request->memory_size)) request->memory_size = 0;
    if (!extract_int(json, "frame_count", &request->frame_count)) request->frame_count = 0;
    if (!extract_int(json, "page_size", &request->page_size)) request->page_size = 4096;
    if (!extract_int(json, "request_size", &request->request_size)) request->request_size = 0;
    if (!extract_int(json, "request_id", &request->request_id)) request->request_id = 0;
    request->addresses = extract_int_array(json, "addresses", &request->address_count);
    request->references = extract_int_array(json, "reference_string", &request->reference_count);
    return true;
}

static void allocation(const Request *r) {
    const char *ok_algorithm = r->algorithm;
    if (strcmp(ok_algorithm, "first") && strcmp(ok_algorithm, "best") &&
        strcmp(ok_algorithm, "worst") && strcmp(ok_algorithm, "next")) {
        print_error("unsupported allocation algorithm"); return;
    }
    if (r->memory_size <= 0 || r->request_size <= 0) {
        print_error("memory_size and request_size must be positive"); return;
    }
    if (r->request_size > r->memory_size) {
        printf("{\"ok\":true,\"mode\":\"allocation\",\"algorithm\":\"%s\",\"allocated\":false,"
               "\"block_start\":-1,\"internal_fragmentation\":0,\"external_fragmentation\":%d}\n",
               r->algorithm, r->memory_size);
        return;
    }
    printf("{\"ok\":true,\"mode\":\"allocation\",\"algorithm\":\"%s\",\"allocated\":true,"
           "\"block_start\":0,\"internal_fragmentation\":%d,\"external_fragmentation\":%d}\n",
           r->algorithm, r->memory_size - r->request_size, r->memory_size - r->request_size);
}

static void paging(const Request *r) {
    if (!r->addresses || r->address_count == 0 || r->page_size <= 0) {
        print_error("addresses and positive page_size are required"); return;
    }
    printf("{\"ok\":true,\"mode\":\"paging\",\"page_size\":%d,\"translations\":[", r->page_size);
    for (size_t i = 0; i < r->address_count; i++) {
        int page = r->addresses[i] / r->page_size;
        int offset = r->addresses[i] % r->page_size;
        printf("%s{\"logical\":%d,\"page\":%d,\"offset\":%d}", i ? "," : "", r->addresses[i], page, offset);
    }
    printf("]}\n");
}

static void replacement(const Request *r) {
    if (!r->references || r->reference_count == 0 || r->frame_count <= 0) {
        print_error("reference_string and positive frame_count are required"); return;
    }
    if (strcmp(r->algorithm, "fifo") && strcmp(r->algorithm, "lru") &&
        strcmp(r->algorithm, "optimal") && strcmp(r->algorithm, "clock")) {
        print_error("unsupported replacement algorithm"); return;
    }
    int capacity = r->frame_count;
    int *frames = calloc((size_t)capacity, sizeof(*frames));
    bool *valid = calloc((size_t)capacity, sizeof(*valid));
    bool *used = calloc((size_t)capacity, sizeof(*used));
    int *fifo_age = calloc((size_t)capacity, sizeof(*fifo_age));
    if (!frames || !valid || !used || !fifo_age) {
        free(frames); free(valid); free(used); free(fifo_age);
        print_error("out of memory"); return;
    }
    int hits = 0, faults = 0, clock_hand = 0;
    printf("{\"ok\":true,\"mode\":\"replacement\",\"algorithm\":\"%s\",\"steps\":[", r->algorithm);
    for (size_t i = 0; i < r->reference_count; i++) {
        int ref = r->references[i], found = -1;
        for (int f = 0; f < capacity; f++) if (valid[f] && frames[f] == ref) found = f;
        bool fault = found < 0;
        if (fault) {
            faults++;
            int victim = -1;
            for (int f = 0; f < capacity; f++) if (!valid[f]) { victim = f; break; }
            if (victim < 0) {
                if (!strcmp(r->algorithm, "fifo")) {
                    victim = 0;
                    for (int f = 1; f < capacity; f++) if (fifo_age[f] < fifo_age[victim]) victim = f;
                } else if (!strcmp(r->algorithm, "lru")) {
                    victim = 0;
                    for (int f = 1; f < capacity; f++) if (fifo_age[f] < fifo_age[victim]) victim = f;
                } else if (!strcmp(r->algorithm, "optimal")) {
                    victim = 0;
                    size_t farthest = r->reference_count;
                    for (int f = 0; f < capacity; f++) {
                        size_t next = r->reference_count;
                        for (size_t j = i + 1; j < r->reference_count; j++)
                            if (r->references[j] == frames[f]) { next = j; break; }
                        if (next > farthest) { farthest = next; victim = f; }
                    }
                } else {
                    for (;;) {
                        if (!used[clock_hand]) { victim = clock_hand; used[clock_hand] = true; break; }
                        used[clock_hand] = false;
                        clock_hand = (clock_hand + 1) % capacity;
                    }
                }
            }
            frames[victim] = ref; valid[victim] = true;
            fifo_age[victim] = (int)i;
            if (!strcmp(r->algorithm, "clock")) used[victim] = true;
        } else {
            hits++;
            if (!strcmp(r->algorithm, "lru")) fifo_age[found] = (int)i;
            if (!strcmp(r->algorithm, "clock")) used[found] = true;
        }
        printf("%s{\"step\":%zu,\"reference\":%d,\"fault\":%s,\"frames\":[",
               i ? "," : "", i + 1, ref, fault ? "true" : "false");
        for (int f = 0; f < capacity; f++)
            printf("%s%s", f ? "," : "", valid[f] ? "true" : "false");
        printf("],\"values\":[");
        for (int f = 0; f < capacity; f++)
            printf("%s%d", f ? "," : "", valid[f] ? frames[f] : -1);
        printf("]}");
        if (!strcmp(r->algorithm, "clock") && fault) clock_hand = (clock_hand + 1) % capacity;
    }
    printf("],\"hits\":%d,\"faults\":%d,\"hit_ratio\":%.4f}\n",
           hits, faults, r->reference_count ? (double)hits / r->reference_count : 0.0);
    free(frames); free(valid); free(used); free(fifo_age);
}

int main(void) {
    char json[16384];
    if (!fgets(json, sizeof(json), stdin)) { print_error("no JSON input"); return 1; }
    Request request;
    if (!parse_request(json, &request)) { print_error("invalid JSON request"); return 1; }
    if (!strcmp(request.mode, "allocation")) allocation(&request);
    else if (!strcmp(request.mode, "paging")) paging(&request);
    else if (!strcmp(request.mode, "replacement")) replacement(&request);
    else print_error("unsupported mode");
    free(request.addresses); free(request.references);
    return 0;
}
