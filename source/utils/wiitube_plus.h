#ifndef _WIITUBE_PLUS_H_
#define _WIITUBE_PLUS_H_

#include <stddef.h>

#define WTP_MAX_URL 2048
#define WTP_DEFAULT_PROXY_URL "https://wiitube-proxy-production.up.railway.app"
#define WTP_RIITUBE_BASE_URL  "http://riitube.rc24.xyz/video/wii/?q="

struct WTPStreamInfo {
    char videoUrl[WTP_MAX_URL];
    char audioUrl[WTP_MAX_URL];
    char userAgent[160];
    char title[256];
    char error[128];
    bool isLive;
};

struct WTPVideoCard {
    char videoId[32];    /* 11-char videoId, or UC... channelId when isChannel == true */
    char title[128];
    char meta[96];
    char thumbUrl[256];
    int durationSec;
    bool isChannel;
    bool isLive;
};

struct WTPChannelInfo {
    char channelId[32];
    char title[128];
    char customUrl[64];
    char subscriberCount[32];
    char videoCount[32];
    char description[512];
    char avatarUrl[256];
    bool loaded;
};

/* Returns true if uri starts with yt:// */
bool WTP_IsYouTubeUri(const char *uri);

/* Configure/override the live-stream proxy base URL (empty = default Railway URL). */
void WTP_SetProxyUrl(const char *url);
const char *WTP_GetProxyUrl(void);
void WTP_LoadProxyConfig(void);
bool WTP_SaveProxyConfig(const char *url);

/* Resolve a YouTube video ID or yt:// URI:
 * - Normal VODs -> RiiTube (plain HTTP, full-length WiiMC stream)
 * - Live streams -> Wii Tube proxy (/api/stream?id=...&q=...) returning Matroska AAC-LC */
bool WTP_ResolveStream(const char *ytUri, bool isLiveHint, int quality, WTPStreamInfo *out);

/* Query the Wii Tube proxy /wiimc/ search endpoint and return video/channel cards. */
int WTP_SearchCards(const char *query, WTPVideoCard *out, int max_out);

/* Fetch public channel metadata and tab cards (0=Home, 1=Videos, 2=Shorts, 3=Live). */
bool WTP_FetchChannelInfo(const char *channelId, const char *fallbackTitle, WTPChannelInfo *out);
int WTP_GetChannelTabCards(const char *channelId, int tab, WTPVideoCard *out, int max_out);

/* Last diagnostic error from WTP_SearchCards / WTP_ResolveStream. */
const char *WTP_GetLastError(void);

struct WTPVideoInfo {
    char title[160];
    char author[80];
    char views[32];
    char likes[32];
    char description[1200];
    bool isLive;
    bool loaded;
};

/* Fetch title, creator, views, likes, and description via proxy /api/info. */
bool WTP_FetchVideoInfo(const char *videoId, WTPVideoInfo *out);

#endif
