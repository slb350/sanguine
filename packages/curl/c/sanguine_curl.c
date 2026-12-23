#include <curl/curl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static pthread_once_t g_curl_init_once = PTHREAD_ONCE_INIT;

static void init_curl_global(void) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

typedef struct {
    CURLM *multi;
    CURL *easy;
    struct curl_slist *headers;
    char *body_copy;
    uint8_t *buf;
    size_t buf_len;
    size_t buf_cap;
    size_t buf_off;
    uint8_t *hdr_buf;
    size_t hdr_len;
    size_t hdr_cap;
    int done;
    int oom;
    CURLcode result;
    char errbuf[CURL_ERROR_SIZE];
} SanguineCurlHandle;

static size_t on_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
    SanguineCurlHandle *h = (SanguineCurlHandle *)userdata;
    if (!h || h->oom) return 0;
    if (size != 0 && nmemb > SIZE_MAX / size) {
        h->oom = 1;
        return 0;
    }
    size_t total = size * nmemb;
    if (total == 0) return 0;

    /* Compact buffer if drained or before growing */
    if (h->buf_off == h->buf_len) {
        h->buf_off = 0;
        h->buf_len = 0;
    } else if (h->buf_off > 0 && (h->buf_len + total > h->buf_cap || (h->buf_off > 65536 && h->buf_off * 2 >= h->buf_len))) {
        size_t rem = h->buf_len - h->buf_off;
        memmove(h->buf, h->buf + h->buf_off, rem);
        h->buf_off = 0;
        h->buf_len = rem;
    }

    size_t unread = h->buf_len - h->buf_off;
    if (total > SIZE_MAX - h->buf_len || total > SIZE_MAX - unread) {
        h->oom = 1;
        return 0;
    }
    /* Hard safety cap at 32 MiB queued unread data */
    if (unread + total > 32U * 1024U * 1024U) {
        h->oom = 1;
        return 0;
    }
    size_t need = h->buf_len + total;
    if (need > h->buf_cap) {
        size_t new_cap = h->buf_cap ? h->buf_cap * 2 : 16384;
        while (new_cap < need) {
            if (new_cap > SIZE_MAX / 2) {
                new_cap = need;
                break;
            }
            new_cap *= 2;
        }
        uint8_t *nb = (uint8_t *)realloc(h->buf, new_cap);
        if (!nb) {
            h->oom = 1;
            return 0;
        }
        h->buf = nb;
        h->buf_cap = new_cap;
    }
    memcpy(h->buf + h->buf_len, ptr, total);
    h->buf_len += total;
    return total;
}

static size_t on_header_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
    SanguineCurlHandle *h = (SanguineCurlHandle *)userdata;
    if (!h) return 0;
    if (size != 0 && nmemb > SIZE_MAX / size) return 0;
    size_t total = size * nmemb;
    if (total == 0) return 0;
    /* Reset captured headers on a new HTTP status line (e.g. after 100 Continue) */
    if (total >= 5 && memcmp(ptr, "HTTP/", 5) == 0) {
        h->hdr_len = 0;
        return total;
    }
    const size_t max_hdrs = 32U * 1024U;
    if (h->hdr_len >= max_hdrs) return total;
    size_t take = total;
    if (take > max_hdrs - h->hdr_len) take = max_hdrs - h->hdr_len;
    size_t need = h->hdr_len + take;
    if (need > h->hdr_cap) {
        size_t new_cap = h->hdr_cap ? h->hdr_cap * 2 : 4096;
        while (new_cap < need) new_cap *= 2;
        if (new_cap > max_hdrs) new_cap = max_hdrs;
        uint8_t *nb = (uint8_t *)realloc(h->hdr_buf, new_cap);
        if (!nb) return total;
        h->hdr_buf = nb;
        h->hdr_cap = new_cap;
    }
    memcpy(h->hdr_buf + h->hdr_len, ptr, take);
    h->hdr_len += take;
    return total;
}

static void drain_multi_info(SanguineCurlHandle *h) {
    int msgs_left = 0;
    CURLMsg *msg = NULL;
    while ((msg = curl_multi_info_read(h->multi, &msgs_left)) != NULL) {
        if (msg->msg == CURLMSG_DONE && msg->easy_handle == h->easy) {
            h->done = 1;
            h->result = msg->data.result;
        }
    }
}

/* Bits of `flags`, mirrored in curl.blood. */
#define SANGUINE_POST 1
#define SANGUINE_NO_PROXY 2

uint64_t sanguine_curl_open(
    const uint8_t *url_ptr, size_t url_len,
    uint8_t flags,
    const uint8_t *hdr_ptr, size_t hdr_len,
    const uint8_t *body_ptr, size_t body_len,
    uint64_t total_timeout_ms,
    uint64_t idle_timeout_ms
) {
    int is_post = (flags & SANGUINE_POST) != 0;
    pthread_once(&g_curl_init_once, init_curl_global);

    if (!url_ptr || url_len == 0 || url_len > 65536) return 0;

    SanguineCurlHandle *h = (SanguineCurlHandle *)calloc(1, sizeof(SanguineCurlHandle));
    if (!h) return 0;
    h->result = CURLE_OK;

    char *url_c = (char *)malloc(url_len + 1);
    if (!url_c) {
        free(h);
        return 0;
    }
    memcpy(url_c, url_ptr, url_len);
    url_c[url_len] = '\0';
    if (strlen(url_c) != url_len) {
        /* Reject embedded NUL in URL */
        free(url_c);
        free(h);
        return 0;
    }

    h->multi = curl_multi_init();
    h->easy = curl_easy_init();
    if (!h->multi || !h->easy) {
        free(url_c);
        if (h->easy) curl_easy_cleanup(h->easy);
        if (h->multi) curl_multi_cleanup(h->multi);
        free(h);
        return 0;
    }

    curl_easy_setopt(h->easy, CURLOPT_URL, url_c);
    free(url_c);

    curl_easy_setopt(h->easy, CURLOPT_ERRORBUFFER, h->errbuf);
    curl_easy_setopt(h->easy, CURLOPT_NOSIGNAL, 1L);
#ifdef CURLOPT_PROTOCOLS_STR
    curl_easy_setopt(h->easy, CURLOPT_PROTOCOLS_STR, "http,https");
#else
    curl_easy_setopt(h->easy, CURLOPT_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif
    curl_easy_setopt(h->easy, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(h->easy, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(h->easy, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2TLS);
    curl_easy_setopt(h->easy, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(h->easy, CURLOPT_CONNECTTIMEOUT_MS, 15000L);
    if (flags & SANGUINE_NO_PROXY) {
        /* An empty string also overrides `http_proxy` and friends. */
        curl_easy_setopt(h->easy, CURLOPT_PROXY, "");
    }
    if (total_timeout_ms > 0) {
        long tms = total_timeout_ms > (uint64_t)0x7fffffff ? (long)0x7fffffff : (long)total_timeout_ms;
        curl_easy_setopt(h->easy, CURLOPT_TIMEOUT_MS, tms);
    }
    if (idle_timeout_ms > 0) {
        uint64_t secs = (idle_timeout_ms + 999U) / 1000U;
        if (secs == 0) secs = 1;
        long s = secs > (uint64_t)0x7fffffff ? (long)0x7fffffff : (long)secs;
        curl_easy_setopt(h->easy, CURLOPT_LOW_SPEED_LIMIT, 1L);
        curl_easy_setopt(h->easy, CURLOPT_LOW_SPEED_TIME, s);
    }
    curl_easy_setopt(h->easy, CURLOPT_WRITEFUNCTION, on_write_cb);
    curl_easy_setopt(h->easy, CURLOPT_WRITEDATA, h);
    curl_easy_setopt(h->easy, CURLOPT_HEADERFUNCTION, on_header_cb);
    curl_easy_setopt(h->easy, CURLOPT_HEADERDATA, h);

    if (is_post) {
        curl_easy_setopt(h->easy, CURLOPT_POST, 1L);
        if (body_ptr && body_len > 0) {
            h->body_copy = (char *)malloc(body_len);
            if (!h->body_copy) {
                curl_easy_cleanup(h->easy);
                curl_multi_cleanup(h->multi);
                free(h);
                return 0;
            }
            memcpy(h->body_copy, body_ptr, body_len);
            curl_easy_setopt(h->easy, CURLOPT_POSTFIELDS, h->body_copy);
            curl_easy_setopt(h->easy, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)body_len);
        } else {
            curl_easy_setopt(h->easy, CURLOPT_POSTFIELDS, "");
            curl_easy_setopt(h->easy, CURLOPT_POSTFIELDSIZE, 0L);
        }
    }

    /* Parse newline-separated headers */
    if (hdr_ptr && hdr_len > 0) {
        size_t start = 0;
        while (start < hdr_len) {
            size_t end = start;
            while (end < hdr_len && hdr_ptr[end] != '\n') end++;
            size_t line_len = end - start;
            if (line_len > 0) {
                char *line = (char *)malloc(line_len + 1);
                if (!line) {
                    if (h->headers) curl_slist_free_all(h->headers);
                    free(h->body_copy);
                    curl_easy_cleanup(h->easy);
                    curl_multi_cleanup(h->multi);
                    free(h);
                    return 0;
                }
                memcpy(line, hdr_ptr + start, line_len);
                line[line_len] = '\0';
                struct curl_slist *next = curl_slist_append(h->headers, line);
                free(line);
                if (!next) {
                    if (h->headers) curl_slist_free_all(h->headers);
                    free(h->body_copy);
                    curl_easy_cleanup(h->easy);
                    curl_multi_cleanup(h->multi);
                    free(h);
                    return 0;
                }
                h->headers = next;
            }
            start = (end < hdr_len) ? (end + 1) : hdr_len;
        }
    }
    if (is_post) {
        /* Always suppress Expect: 100-continue stalls on POST, even with zero custom headers */
        struct curl_slist *no_exp = curl_slist_append(h->headers, "Expect:");
        if (no_exp) h->headers = no_exp;
    }
    if (h->headers) {
        curl_easy_setopt(h->easy, CURLOPT_HTTPHEADER, h->headers);
    }

    CURLMcode mc = curl_multi_add_handle(h->multi, h->easy);
    if (mc != CURLM_OK) {
        if (h->headers) curl_slist_free_all(h->headers);
        free(h->body_copy);
        curl_easy_cleanup(h->easy);
        curl_multi_cleanup(h->multi);
        free(h);
        return 0;
    }

    int running = 0;
    curl_multi_perform(h->multi, &running);
    drain_multi_info(h);
    return (uint64_t)(uintptr_t)h;
}

int64_t sanguine_curl_poll_read(
    uint64_t handle,
    uint8_t *out_ptr, size_t out_len,
    uint32_t poll_ms
) {
    SanguineCurlHandle *h = (SanguineCurlHandle *)(uintptr_t)handle;
    if (!h || !out_ptr || out_len == 0) return -2;

    if (h->buf_off < h->buf_len) {
        size_t avail = h->buf_len - h->buf_off;
        size_t take = avail < out_len ? avail : out_len;
        memcpy(out_ptr, h->buf + h->buf_off, take);
        h->buf_off += take;
        if (h->buf_off == h->buf_len) {
            h->buf_off = 0;
            h->buf_len = 0;
        }
        return (int64_t)take;
    }

    if (!h->done) {
        int running = 0;
        CURLMcode mc = curl_multi_perform(h->multi, &running);
        if (mc != CURLM_OK) {
            h->done = 1;
            h->result = CURLE_RECV_ERROR;
        }
        drain_multi_info(h);

        if (!h->done && h->buf_off == h->buf_len) {
            int numfds = 0;
            curl_multi_poll(h->multi, NULL, 0, (int)poll_ms, &numfds);
            mc = curl_multi_perform(h->multi, &running);
            if (mc != CURLM_OK) {
                h->done = 1;
                h->result = CURLE_RECV_ERROR;
            }
            drain_multi_info(h);
        }
    }

    if (h->buf_off < h->buf_len) {
        size_t avail = h->buf_len - h->buf_off;
        size_t take = avail < out_len ? avail : out_len;
        memcpy(out_ptr, h->buf + h->buf_off, take);
        h->buf_off += take;
        if (h->buf_off == h->buf_len) {
            h->buf_off = 0;
            h->buf_len = 0;
        }
        return (int64_t)take;
    }

    if (!h->done) {
        return -1; /* still running, no bytes yet */
    }
    if (h->oom) {
        return -2;
    }
    if (h->result == CURLE_OPERATION_TIMEDOUT) {
        return -3;
    }
    if (h->result != CURLE_OK) {
        return -2;
    }
    return 0; /* clean EOF */
}

int64_t sanguine_curl_status(uint64_t handle) {
    SanguineCurlHandle *h = (SanguineCurlHandle *)(uintptr_t)handle;
    if (!h || !h->easy) return 0;
    long code = 0;
    if (curl_easy_getinfo(h->easy, CURLINFO_RESPONSE_CODE, &code) != CURLE_OK) {
        return 0;
    }
    return (int64_t)code;
}

uint64_t sanguine_curl_last_error(uint64_t handle, uint8_t *out_ptr, size_t out_len) {
    SanguineCurlHandle *h = (SanguineCurlHandle *)(uintptr_t)handle;
    if (!h || !out_ptr || out_len == 0) return 0;
    const char *msg = h->errbuf[0] != '\0' ? h->errbuf : curl_easy_strerror(h->result);
    if (!msg) return 0;
    size_t n = strlen(msg);
    if (n > out_len) n = out_len;
    memcpy(out_ptr, msg, n);
    return (uint64_t)n;
}

uint64_t sanguine_curl_resp_headers(uint64_t handle, uint8_t *out_ptr, size_t out_len) {
    SanguineCurlHandle *h = (SanguineCurlHandle *)(uintptr_t)handle;
    if (!h || !out_ptr || out_len == 0 || !h->hdr_buf || h->hdr_len == 0) return 0;
    size_t n = h->hdr_len < out_len ? h->hdr_len : out_len;
    memcpy(out_ptr, h->hdr_buf, n);
    return (uint64_t)n;
}

void sanguine_curl_close(uint64_t handle) {
    SanguineCurlHandle *h = (SanguineCurlHandle *)(uintptr_t)handle;
    if (!h) return;
    if (h->multi && h->easy) {
        curl_multi_remove_handle(h->multi, h->easy);
    }
    if (h->easy) curl_easy_cleanup(h->easy);
    if (h->multi) curl_multi_cleanup(h->multi);
    if (h->headers) curl_slist_free_all(h->headers);
    free(h->body_copy);
    free(h->hdr_buf);
    free(h->buf);
    free(h);
}
