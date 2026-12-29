#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include <gccore.h>
#include "utils/wiitube_plus.h"
#include "utils/http.h"
#include "main/wiimc.h"
#include "devices/netmanager.h"

static char g_wtp_proxy_url[256] = WTP_DEFAULT_PROXY_URL;
static bool g_wtp_proxy_loaded = false;
static char g_wtp_last_err[160] = "";

void WTP_LoadProxyConfig(void)
{
    g_wtp_proxy_loaded = true;
    FILE *fp = fopen("sd:/apps/wiitubeplus/proxy.txt", "rb");
    if (!fp) return;
    char line[256] = {0};
    if (fgets(line, sizeof(line), fp)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n' || line[len - 1] == ' '))
            line[--len] = '\0';
        if (line[0]) WTP_SetProxyUrl(line);
    }
    fclose(fp);
}

bool WTP_SaveProxyConfig(const char *url)
{
    WTP_SetProxyUrl(url);
    FILE *fp = fopen("sd:/apps/wiitubeplus/proxy.txt", "wb");
    if (!fp) return false;
    fprintf(fp, "%s\n", WTP_GetProxyUrl());
    fclose(fp);
    return true;
}

const char *WTP_GetLastError(void)
{
    return g_wtp_last_err;
}

static void wtp_decode_xml_entities(char *s)
{
    if (!s) return;
    char *r = s, *w = s;
    while (*r) {
        if (*r == '&') {
            if (strncmp(r, "&amp;", 5) == 0) { *w++ = '&'; r += 5; continue; }
            if (strncmp(r, "&quot;", 6) == 0) { *w++ = '"'; r += 6; continue; }
            if (strncmp(r, "&#x27;", 6) == 0) { *w++ = '\''; r += 6; continue; }
            if (strncmp(r, "&#39;", 5) == 0) { *w++ = '\''; r += 5; continue; }
            if (strncmp(r, "&lt;", 4) == 0) { *w++ = '<'; r += 4; continue; }
            if (strncmp(r, "&gt;", 4) == 0) { *w++ = '>'; r += 4; continue; }
        }
        *w++ = *r++;
    }
    *w = '\0';
}

bool WTP_IsYouTubeUri(const char *uri)
{
    return (uri && strncmp(uri, "yt://", 5) == 0);
}

void WTP_SetProxyUrl(const char *url)
{
    if (!url || !url[0]) {
        strncpy(g_wtp_proxy_url, WTP_DEFAULT_PROXY_URL, sizeof(g_wtp_proxy_url) - 1);
        g_wtp_proxy_url[sizeof(g_wtp_proxy_url) - 1] = '\0';
        return;
    }
    strncpy(g_wtp_proxy_url, url, sizeof(g_wtp_proxy_url) - 1);
    g_wtp_proxy_url[sizeof(g_wtp_proxy_url) - 1] = '\0';
    size_t len = strlen(g_wtp_proxy_url);
    while (len > 0 && g_wtp_proxy_url[len - 1] == '/') {
        g_wtp_proxy_url[--len] = '\0';
    }
}

const char *WTP_GetProxyUrl(void)
{
    if (!g_wtp_proxy_loaded) WTP_LoadProxyConfig();
    return g_wtp_proxy_url[0] ? g_wtp_proxy_url : WTP_DEFAULT_PROXY_URL;
}

static void wtp_extract_id11(const char *ytUri, char outId[12])
{
    outId[0] = '\0';
    if (!ytUri) return;
    const char *p = ytUri;
    if (strncmp(p, "yt://watch/", 11) == 0) p += 11;
    else if (strncmp(p, "yt://", 5) == 0) p += 5;

    const char *v = strstr(p, "v=");
    if (v) p = v + 2;

    int i = 0;
    while (p[i] && i < 11 && (isalnum((unsigned char)p[i]) || p[i] == '-' || p[i] == '_')) {
        outId[i] = p[i];
        i++;
    }
    outId[i] = '\0';
}

static void wtp_urlencode(const char *src, char *dst, size_t cap)
{
    size_t j = 0;
    static const char hex[] = "0123456789ABCDEF";
    for (size_t i = 0; src[i] && j + 4 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            dst[j++] = (char)c;
        } else if (c == ' ') {
            dst[j++] = '+';
        } else {
            dst[j++] = '%';
            dst[j++] = hex[(c >> 4) & 0xF];
            dst[j++] = hex[c & 0xF];
        }
    }
    dst[j] = '\0';
}

static bool wtp_json_get_str(const char *json, const char *key, char *out, size_t cap)
{
    if (!json || !key || !out || cap == 0) return false;
    out[0] = '\0';
    char pat[80];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':' || *p == '\r' || *p == '\n') p++;
    if (*p != '"') return false;
    p++;
    size_t j = 0;
    while (*p && *p != '"' && j + 1 < cap) {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n') out[j++] = ' ';
            else if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) {
                p += 4;
                out[j++] = ' ';
            } else {
                out[j++] = *p;
            }
        } else {
            out[j++] = *p;
        }
        p++;
    }
    out[j] = '\0';
    return j > 0;
}

bool WTP_ResolveStream(const char *ytUri, bool isLiveHint, int quality, WTPStreamInfo *out)
{
    if (!ytUri || !out) return false;
    memset(out, 0, sizeof(*out));
    strncpy(out->userAgent, UA_NAME "/" UA_VERSION, sizeof(out->userAgent) - 1);

    char id11[12];
    wtp_extract_id11(ytUri, id11);
    if (strlen(id11) != 11) {
        snprintf(out->error, sizeof(out->error), "Invalid YouTube video ID.");
        return false;
    }

    if (quality < 0 || quality > 3) quality = 2;

    /* Normal VODs use RiiTube (plain HTTP, fast start, seekable in WiiMC+). */
    if (!isLiveHint) {
        snprintf(out->videoUrl, sizeof(out->videoUrl), "%s%s", WTP_RIITUBE_BASE_URL, id11);
        out->isLive = false;
        return true;
    }

    /* Live streams route through Wii Tube proxy/Railway (Matroska + AAC-LC). */
    char apiUrl[512];
    snprintf(apiUrl, sizeof(apiUrl), "%s/api/stream?id=%s&q=%d", WTP_GetProxyUrl(), id11, quality);
    char *buf = (char *)malloc(16384);
    if (!buf) {
        snprintf(out->error, sizeof(out->error), "Out of memory.");
        return false;
    }
    http_cancel = false;
    u32 got = http_request(apiUrl, NULL, buf, 16383, true);
    if (got == 0) {
        free(buf);
        snprintf(out->error, sizeof(out->error), "Live proxy unreachable.");
        return false;
    }
    buf[got] = '\0';

    bool ok = wtp_json_get_str(buf, "streamUrl", out->videoUrl, sizeof(out->videoUrl));
    wtp_json_get_str(buf, "title", out->title, sizeof(out->title));
    if (!ok) {
        if (!wtp_json_get_str(buf, "error", out->error, sizeof(out->error))) {
            snprintf(out->error, sizeof(out->error), "Could not resolve live stream.");
        }
        free(buf);
        return false;
    }
    out->isLive = true;
    free(buf);
    return true;
}

int WTP_SearchCards(const char *query, WTPVideoCard *out, int max_out)
{
    g_wtp_last_err[0] = '\0';
    if (!query || !query[0] || !out || max_out <= 0) {
        snprintf(g_wtp_last_err, sizeof(g_wtp_last_err), "Empty query.");
        return 0;
    }

    if (!NetEnsureUp(15)) {
        snprintf(g_wtp_last_err, sizeof(g_wtp_last_err), "Network not ready (no IP).");
        return 0;
    }

    char qenc[256];
    wtp_urlencode(query, qenc, sizeof(qenc));

    char url[512];
    snprintf(url, sizeof(url), "%s/wiimc/?q=%s", WTP_GetProxyUrl(), qenc);
    const u32 bufCap = 65536;
    char *buf = (char *)malloc(bufCap);
    if (!buf) {
        snprintf(g_wtp_last_err, sizeof(g_wtp_last_err), "Out of memory.");
        return 0;
    }

    http_cancel = false;
    u32 got = http_request(url, NULL, buf, bufCap - 1, true);
    if (got == 0 && strncmp(url, "https://", 8) == 0) {
        /* Fallback to plain HTTP in case TLS/cert fails in Dolphin or older IOS */
        char httpUrl[512];
        snprintf(httpUrl, sizeof(httpUrl), "http://%s", url + 8);
        got = http_request(httpUrl, NULL, buf, bufCap - 1, true);
    }
    if (got == 0) {
        free(buf);
        snprintf(g_wtp_last_err, sizeof(g_wtp_last_err), "0 bytes from proxy.");
        return 0;
    }
    buf[got] = '\0';

    int count = 0;
    const char *p = buf;
    while (count < max_out && (p = strstr(p, "<link ")) != NULL) {
        const char *end = strstr(p, "/>");
        if (!end) break;

        WTPVideoCard *c = &out[count];
        memset(c, 0, sizeof(*c));

        const char *name = strstr(p, "name=\"");
        if (name && name < end) {
            name += 6;
            const char *ne = strchr(name, '"');
            if (ne && ne < end) {
                size_t nlen = (size_t)(ne - name);
                if (nlen >= sizeof(c->title)) nlen = sizeof(c->title) - 1;
                memcpy(c->title, name, nlen);
                c->title[nlen] = '\0';
                wtp_decode_xml_entities(c->title);
            }
        }

        const char *addr = strstr(p, "addr=\"");
        if (addr && addr < end) {
            addr += 6;
            const char *ae = strchr(addr, '"');
            if (ae && ae < end) {
                const char *idPtr = strstr(addr, "/stream/");
                if (idPtr && idPtr + 8 < ae) {
                    idPtr += 8;
                    size_t ilen = 0;
                    while (idPtr + ilen < ae && ilen < 11 &&
                           (isalnum((unsigned char)idPtr[ilen]) || idPtr[ilen] == '-' || idPtr[ilen] == '_')) {
                        c->videoId[ilen] = idPtr[ilen];
                        ilen++;
                    }
                    c->videoId[ilen] = '\0';
                }
            }
        }

        if (strstr(p, "LIVE") && strstr(p, "LIVE") < end) c->isLive = true;

        if (c->videoId[0]) {
            snprintf(c->thumbUrl, sizeof(c->thumbUrl),
                     "https://i.ytimg.com/vi/%s/mqdefault.jpg", c->videoId);
            count++;
        }
        p = end + 2;
    }

    if (count == 0) {
        snprintf(g_wtp_last_err, sizeof(g_wtp_last_err), "No <link> items in %u bytes.", got);
    }

    free(buf);
    return count;
}

bool WTP_FetchChannelInfo(const char *channelId, const char *fallbackTitle, WTPChannelInfo *out)
{
    if (!channelId || !out) return false;
    memset(out, 0, sizeof(*out));
    strncpy(out->channelId, channelId, sizeof(out->channelId) - 1);
    if (fallbackTitle && fallbackTitle[0]) {
        strncpy(out->title, fallbackTitle, sizeof(out->title) - 1);
    }
    out->loaded = true;
    return true;
}

int WTP_GetChannelTabCards(const char *channelId, int tab, WTPVideoCard *out, int max_out)
{
    if (!channelId || !channelId[0] || !out || max_out <= 0) return 0;
    char q[128];
    if (tab == 2) snprintf(q, sizeof(q), "%s shorts", channelId);
    else if (tab == 3) snprintf(q, sizeof(q), "%s live", channelId);
    else snprintf(q, sizeof(q), "%s", channelId);
    return WTP_SearchCards(q, out, max_out);
}

bool WTP_FetchVideoInfo(const char *videoId, WTPVideoInfo *out)
{
    if (!videoId || strlen(videoId) != 11 || !out) return false;
    memset(out, 0, sizeof(*out));
    strncpy(out->views, "N/A", sizeof(out->views) - 1);
    strncpy(out->likes, "N/A", sizeof(out->likes) - 1);

    if (!NetEnsureUp(10)) return false;

    char url[512];
    snprintf(url, sizeof(url), "%s/api/info?id=%s", WTP_GetProxyUrl(), videoId);
    char *buf = (char *)malloc(16384);
    if (!buf) return false;

    http_cancel = false;
    u32 got = http_request(url, NULL, buf, 16383, true);
    if (got == 0 && strncmp(url, "https://", 8) == 0) {
        char httpUrl[512];
        snprintf(httpUrl, sizeof(httpUrl), "http://%s", url + 8);
        got = http_request(httpUrl, NULL, buf, 16383, true);
    }
    if (got == 0) {
        free(buf);
        return false;
    }
    buf[got] = '\0';

    wtp_json_get_str(buf, "title", out->title, sizeof(out->title));
    wtp_json_get_str(buf, "author", out->author, sizeof(out->author));
    wtp_json_get_str(buf, "views", out->views, sizeof(out->views));
    wtp_json_get_str(buf, "likes", out->likes, sizeof(out->likes));
    wtp_json_get_str(buf, "description", out->description, sizeof(out->description));
    out->isLive = (strstr(buf, "\"isLive\":true") != NULL || strstr(buf, "\"isLive\": true") != NULL);
    out->loaded = (out->title[0] != 0 || out->description[0] != 0);
    free(buf);
    return out->loaded;
}
